#include "mod/MyMod.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

#include <pl/Input.hpp>

namespace myanmar_unicode {

MyanmarUnicodeMod &MyanmarUnicodeMod::instance() {
    static MyanmarUnicodeMod inst;
    return inst;
}

MyanmarUnicodeMod::MyanmarUnicodeMod() : mSelf(*ll::mod::NativeMod::current()) {}

bool MyanmarUnicodeMod::loadOrRecoverConfig() {
    auto &self = getSelf();
    const auto cfgPath = self.getConfigDir() / "config.json";
    const auto schemaPath = self.getConfigDir() / "config.schema.json";

    mConfigFile.emplace(ModConfig{}, cfgPath, schemaPath);
    if (!mConfigFile->load()) {
        self.getLogger().warn("pl::config load failed; attempting JSON recovery or resetting to defaults");
        bool repaired = false;
        std::error_code ec;
        if (std::filesystem::exists(cfgPath, ec)) {
            try {
                std::ifstream in(cfgPath, std::ios::binary);
                nlohmann::json raw;
                in >> raw;
                mConfig = parseAndMigrateConfigJson(raw, &repaired);
            } catch (const std::exception &ex) {
                self.getLogger().warn("Corrupted config.json ({}), restoring defaults", ex.what());
                mConfig = ModConfig{};
            }
        } else {
            mConfig = ModConfig{};
        }
        mConfigFile->value() = mConfig;
        mConfigFile->save();
        mConfigFile->writeSchema();
    } else {
        mConfig = sanitizeConfig(mConfigFile->value());
        mConfigFile->value() = mConfig;
    }
    return true;
}

bool MyanmarUnicodeMod::load() {
    auto &self = getSelf();
    self.getLogger().info("Loading {} v{}...", kModName, kModVersion);

    std::error_code ec;
    std::filesystem::create_directories(self.getDataDir(), ec);
    if (ec) {
        self.getLogger().error("Failed to create data directory {}: {}", self.getDataDir().string(), ec.message());
        return false;
    }
    std::filesystem::create_directories(self.getConfigDir(), ec);
    if (ec) {
        self.getLogger().error("Failed to create config directory {}: {}", self.getConfigDir().string(), ec.message());
        return false;
    }

    loadOrRecoverConfig();

    std::string fontErr;
    if (!mFontManager.initialize(self.getResourceDir(), self.getDataDir(), mConfig, &fontErr)) {
        self.getLogger().error("FontManager initialization failed: {}", fontErr);
        // Keep mod load non-fatal so LeviLauncher/game stays stable; rendering remains safely inactive
    }

    mRenderer.configure(mConfig, &mFontManager, &mShaper);
    mChat.setEnabled(mConfig.enableChatRendering, mConfig.enableChatInput,
                     mConfig.enableChatMessages, mConfig.enableChatPlayerNames,
                     mConfig.enableChatHistory);

    auto &hooks = RenderHooks::instance();
    hooks.attachDependencies(&mRenderer, &mChat);
    hooks.setEnabled(mConfig.enabled);

    mSettings.initialize(
        self.getId().empty() ? std::string(kModId) : self.getId(),
        &mConfig,
        &mFontManager,
        [this](const ModConfig &updated) { applyConfig(updated); },
        [this]() { clearAllCaches(); });

    registerInputCallbacks();

    self.getLogger().info("Loaded {} (defaultFont={}, importedFonts={})",
                          self.getName(), mConfig.defaultFont, mConfig.importedFonts.size());
    return true;
}

bool MyanmarUnicodeMod::enable() {
    auto &self = getSelf();
    self.getLogger().info("Enabling {}...", kModName);

    auto &hooks = RenderHooks::instance();
    hooks.setEnabled(mConfig.enabled);
    if (!hooks.initialize()) {
        self.getLogger().warn("RenderHooks deferred or failed cleanly; game stability preserved");
    }

    mSettings.registerMenus();
    return true;
}

bool MyanmarUnicodeMod::disable() {
    auto &self = getSelf();
    self.getLogger().info("Disabling {}...", kModName);

    RenderHooks::instance().setEnabled(false);
    mSettings.unregisterMenus();
    if (mConfigFile) {
        mConfigFile->value() = mConfig;
        mConfigFile->save();
    }
    return true;
}

bool MyanmarUnicodeMod::unload() {
    auto &self = getSelf();
    self.getLogger().info("Unloading {}...", kModName);

    mSettings.unregisterMenus();
    RenderHooks::instance().shutdown();
    clearAllCaches();
    mFontManager.shutdown();

    if (mConfigFile) {
        mConfigFile->value() = mConfig;
        mConfigFile->save();
        mConfigFile.reset();
    }
    return true;
}

void MyanmarUnicodeMod::applyConfig(const ModConfig &updated) {
    mConfig = sanitizeConfig(updated);
    if (mConfigFile) {
        mConfigFile->value() = mConfig;
        mConfigFile->save();
    }
    mRenderer.configure(mConfig, &mFontManager, &mShaper);
    mChat.setEnabled(mConfig.enableChatRendering, mConfig.enableChatInput,
                     mConfig.enableChatMessages, mConfig.enableChatPlayerNames,
                     mConfig.enableChatHistory);
    RenderHooks::instance().setEnabled(mConfig.enabled);
}

void MyanmarUnicodeMod::clearAllCaches() {
    mShaper.clearCache();
    mFontManager.clearAllGlyphCaches();
}

void MyanmarUnicodeMod::registerInputCallbacks() {
    if (mInputRegistered) return;
    mInputRegistered = true;

    pl::input::registerTouchCallback([this](const pl::input::TouchEvent &ev) {
        return mSettings.handleTouchEvent(ev.action, ev.x, ev.y);
    });

    pl::input::registerTextInputCallback([this](const pl::input::TextInputEvent &ev) {
        if (mConfig.enabled && mConfig.enableChatInput) {
            mChat.recordCommittedImeText(ev.text);
        }
        // Return false so Minecraft receives the original UTF-8 Myanmar IME text unchanged
        return false;
    });

    pl::input::registerKeyCallback([this](const pl::input::KeyEvent &ev) {
        if (mConfig.enabled && mConfig.enableChatInput && ev.isKeyDown &&
            ev.unicodeChar >= 0x1000 && ev.unicodeChar <= 0x109F) {
            const auto utf8 = MyanmarShaper::encodeUtf8({ev.unicodeChar});
            mChat.recordCommittedImeText(utf8);
        }
        return false;
    });
}

} // namespace myanmar_unicode
