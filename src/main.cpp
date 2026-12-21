#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <vector>
#include <random>
#include <cmath>
#include <chrono>

using namespace geode::prelude;

class ProceduralClickEngine {
private:
    std::vector<FMOD::Sound*> m_normalClicks;
    std::vector<FMOD::Sound*> m_spamClicks;
    std::vector<FMOD::Sound*> m_releases;
    bool m_initialized = false;
    int m_lastNormalIdx = -1;
    int m_lastSpamIdx = -1;
    int m_lastReleaseIdx = -1;
    std::chrono::steady_clock::time_point m_lastPushTime;

    FMOD::Sound* synthesizeClick(FMOD::System* system, float baseFreq, float decayMs, float noiseMix, unsigned int seed) {
        const int sampleRate = 44100;
        const int totalSamples = static_cast<int>((decayMs / 1000.0f) * sampleRate);
        std::vector<int16_t> pcmData(totalSamples);

        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);

        float lpFilter = 0.0f;
        for (int i = 0; i < totalSamples; ++i) {
            float t = static_cast<float>(i) / sampleRate;
            float progress = static_cast<float>(i) / totalSamples;

            // Envelope exponencial ultrarrapido (impacto do switch)
            float env = std::exp(-progress * 9.5f);
            
            // Transiente inicial nos primeiros 2ms (estalido agudo)
            float transient = (t < 0.002f) ? (1.0f - (t / 0.002f)) * 1.4f : 0.0f;

            // Ruido filtrado + ressonancia da carcaca do mouse
            float white = dist(rng);
            lpFilter = lpFilter * 0.65f + white * 0.35f;
            float body = std::sin(2.0f * 3.14159265f * baseFreq * t) * std::exp(-progress * 14.0f);

            float sample = ((lpFilter * noiseMix) + (body * (1.0f - noiseMix)) + (white * transient * 0.5f)) * env;
            sample = std::clamp(sample, -1.0f, 1.0f);
            pcmData[i] = static_cast<int16_t>(sample * 32767.0f);
        }

        FMOD_CREATESOUNDEXINFO exinfo{};
        exinfo.cbsize = sizeof(FMOD_CREATESOUNDEXINFO);
        exinfo.length = totalSamples * sizeof(int16_t);
        exinfo.numchannels = 1;
        exinfo.defaultfrequency = sampleRate;
        exinfo.format = FMOD_SOUND_FORMAT_PCM16;

        FMOD::Sound* sound = nullptr;
        system->createSound(
            reinterpret_cast<const char*>(pcmData.data()),
            FMOD_OPENMEMORY | FMOD_OPENRAW | FMOD_CREATESAMPLE,
            &exinfo,
            &sound
        );
        return sound;
    }

public:
    static ProceduralClickEngine& get() {
        static ProceduralClickEngine instance;
        return instance;
    }

    void init() {
        if (m_initialized) return;
        auto system = FMODAudioEngine::sharedEngine()->m_system;
        if (!system) return;

        // Gera 5 variacoes de clique normal (mais encorpados)
        for (int i = 0; i < 5; ++i) {
            m_normalClicks.push_back(synthesizeClick(system, 1650.0f + (i * 85.0f), 26.0f, 0.68f, 100 + i));
        }
        // Gera 6 variacoes de spam (mais secos, curtos e rapidissimos, estilo Sayodevice/Viper)
        for (int i = 0; i < 6; ++i) {
            m_spamClicks.push_back(synthesizeClick(system, 2100.0f + (i * 95.0f), 15.0f, 0.76f, 200 + i));
        }
        // Gera 4 variacoes de release (mais suaves e agudos)
        for (int i = 0; i < 4; ++i) {
            m_releases.push_back(synthesizeClick(system, 2500.0f + (i * 110.0f), 14.0f, 0.80f, 300 + i));
        }

        m_lastPushTime = std::chrono::steady_clock::now();
        m_initialized = true;
    }

    void play(bool down, float baseVolume, int spamThresholdMs) {
        init();
        auto system = FMODAudioEngine::sharedEngine()->m_system;
        if (!system) return;

        static std::mt19937 rng(std::random_device{}());
        FMOD::Sound* chosenSound = nullptr;
        float finalVolume = baseVolume;
        float pitch = 1.0f;

        if (down) {
            auto now = std::chrono::steady_clock::now();
            auto deltaMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastPushTime).count();
            m_lastPushTime = now;

            bool isSpam = (deltaMs > 0 && deltaMs < spamThresholdMs);

            if (isSpam && !m_spamClicks.empty()) {
                int idx = rng() % m_spamClicks.size();
                if (idx == m_lastSpamIdx) idx = (idx + 1) % m_spamClicks.size();
                m_lastSpamIdx = idx;
                chosenSound = m_spamClicks[idx];

                // Volume levemente reduzido no spam rapido para realismo
                float speedFactor = std::clamp(static_cast<float>(deltaMs) / spamThresholdMs, 0.65f, 1.0f);
                finalVolume *= (0.78f + 0.22f * speedFactor);
                std::uniform_real_distribution<float> pDist(0.96f, 1.05f);
                pitch = pDist(rng);
            } else if (!m_normalClicks.empty()) {
                int idx = rng() % m_normalClicks.size();
                if (idx == m_lastNormalIdx) idx = (idx + 1) % m_normalClicks.size();
                m_lastNormalIdx = idx;
                chosenSound = m_normalClicks[idx];

                std::uniform_real_distribution<float> pDist(0.97f, 1.03f);
                pitch = pDist(rng);
            }
        } else if (!m_releases.empty()) {
            int idx = rng() % m_releases.size();
            if (idx == m_lastReleaseIdx) idx = (idx + 1) % m_releases.size();
            m_lastReleaseIdx = idx;
            chosenSound = m_releases[idx];

            finalVolume *= 0.65f;
            std::uniform_real_distribution<float> pDist(0.96f, 1.04f);
            pitch = pDist(rng);
        }

        if (chosenSound) {
            FMOD::Channel* channel = nullptr;
            if (system->playSound(chosenSound, nullptr, true, &channel) == FMOD_OK && channel) {
                channel->setPitch(pitch);
                channel->setVolume(finalVolume);
                channel->setPaused(false);
            }
        }
    }
};

class $modify(XaClickBotLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        // Apenas botao de pulo (1)
        if (button != 1) return;

        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return;
        if (!down && !mod->getSettingValue<bool>("releases")) return;

        float volume = static_cast<float>(mod->getSettingValue<double>("volume"));
        int spamMs = static_cast<int>(mod->getSettingValue<int64_t>("spam-threshold"));

        ProceduralClickEngine::get().play(down, volume, spamMs);
    }
};
