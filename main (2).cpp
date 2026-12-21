#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

class $modify(ClickbotLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return;
        if (!down && !mod->getSettingValue<bool>("releases")) return;

        auto file = mod->getResourcesDir() / (down ? "click.wav" : "release.wav");
        auto volume = static_cast<float>(mod->getSettingValue<double>("volume"));

        FMODAudioEngine::sharedEngine()->playEffect(
            utils::string::pathToString(file), 1.f, 0.f, volume
        );
    }
};
