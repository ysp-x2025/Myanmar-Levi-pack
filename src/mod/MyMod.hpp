#pragma once

#include "chat/ChatIntegration.hpp"
#include "font/FontManager.hpp"
#include "hooks/RenderHooks.hpp"
#include "mod/Config.hpp"
#include "render/TextRenderer.hpp"
#include "text/MyanmarShaper.hpp"
#include "ui/ModSettings.hpp"

#include <memory>
#include <optional>

#include <pl/Mod.hpp>

namespace myanmar_unicode {

class MyanmarUnicodeMod {
public:
    static MyanmarUnicodeMod &instance();
    MyanmarUnicodeMod();

    [[nodiscard]] ll::mod::NativeMod &getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();
    bool unload();

private:
    void applyConfig(const ModConfig &updated);
    void clearAllCaches();
    bool loadOrRecoverConfig();
    void registerInputCallbacks();

    ll::mod::NativeMod &mSelf;
    ModConfig mConfig{};
    std::optional<pl::config::ConfigFile<ModConfig>> mConfigFile;

    FontManager mFontManager;
    MyanmarShaper mShaper;
    TextRenderer mRenderer;
    ChatIntegration mChat;
    ModSettings mSettings;
    bool mInputRegistered{false};
};

} // namespace myanmar_unicode
