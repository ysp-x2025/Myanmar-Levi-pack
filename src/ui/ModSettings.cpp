#include "ui/ModSettings.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#include <pl/ModMenu.hpp>

namespace myanmar_unicode {

namespace {
constexpr const char *kModGeneralId = "myanmar_unicode.general";
constexpr const char *kModChatId = "myanmar_unicode.chat";
constexpr const char *kModItemsId = "myanmar_unicode.items";
constexpr const char *kModScreensId = "myanmar_unicode.screens";
constexpr const char *kModFontsId = "myanmar_unicode.fonts";
constexpr const char *kModAdvancedId = "myanmar_unicode.advanced";

constexpr const char *kSamplePreviewText =
    "မင်္ဂလာပါ · မြန်မာဘာသာ · ကွန်ပျူတာ · ကျောင်းသား · ပြည်ထောင်စု";

bool parseBoolStr(std::string_view v, bool fallback) {
    if (v == "true" || v == "1" || v == "ON" || v == "on") return true;
    if (v == "false" || v == "0" || v == "OFF" || v == "off") return false;
    return fallback;
}

float parseFloatStr(std::string_view v, float fallback) {
    try {
        return std::stof(std::string(v));
    } catch (...) {
        return fallback;
    }
}

int parseIntStr(std::string_view v, int fallback) {
    try {
        return std::stoi(std::string(v));
    } catch (...) {
        return fallback;
    }
}

std::string compatibilityLabel(const HookStatusSnapshot &snap) {
    switch (snap.state) {
        case CompatibilityState::VerifiedTarget:
            return "Active (Verified 1.26.60-1.26.66)";
        case CompatibilityState::CompatibleFallback:
            return "Active (Fallback Path)";
        case CompatibilityState::UnsupportedOrFailed:
            return "Disabled (Hook Incompatible)";
        case CompatibilityState::Pending:
        default:
            return "Waiting for Minecraft";
    }
}

std::vector<unsigned char> readFileBytes(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto sz = in.tellg();
    if (sz <= 0 || sz > 32 * 1024 * 1024) return {};
    in.seekg(0, std::ios::beg);
    std::vector<unsigned char> buf(static_cast<std::size_t>(sz));
    if (!in.read(reinterpret_cast<char *>(buf.data()), sz)) return {};
    return buf;
}

std::string fontPreviewKey(const std::string &fileName) {
    return "myanmar_preview_" + fileName;
}
} // namespace

void ModSettings::initialize(const std::string &modId,
                             ModConfig *config,
                             FontManager *fontManager,
                             ConfigApplyCallback onConfigChanged,
                             CacheClearCallback onClearCache) {
    std::lock_guard<std::mutex> lock(mMutex);
    mModId = modId;
    mConfig = config;
    mFontManager = fontManager;
    mOnConfigChanged = std::move(onConfigChanged);
    mOnClearCache = std::move(onClearCache);
}

void ModSettings::registerFontsForPreview() {
    if (!mFontManager) return;
    const auto fonts = mFontManager->listInstalledFonts();
    for (const auto &meta : fonts) {
        auto bytes = readFileBytes(meta.filePath);
        if (!bytes.empty()) {
            pl::modmenu::registerFont(fontPreviewKey(meta.fileName), bytes);
        }
    }
}

std::string ModSettings::buildFontRadioList(const std::string &currentValue, bool allowDefaultInherit) const {
    std::vector<std::string> options;
    if (allowDefaultInherit) {
        options.emplace_back("Inherit Default");
    }
    if (mFontManager) {
        const auto installed = mFontManager->listInstalledFonts();
        for (const auto &f : installed) {
            options.push_back(f.fileName);
        }
    } else {
        options.emplace_back(std::string(kDefaultFontFilename));
    }

    std::string active = currentValue;
    if (active.empty()) {
        active = allowDefaultInherit ? "Inherit Default" : std::string(kDefaultFontFilename);
    }
    if (std::find(options.begin(), options.end(), active) == options.end()) {
        active = options.front();
    }

    std::string out = active;
    for (const auto &opt : options) {
        out += ",";
        out += opt;
    }
    return out;
}

void ModSettings::registerMenus() {
    if (!mConfig) return;
    unregisterMenus();
    registerFontsForPreview();

    const ModConfig cfg = *mConfig;
    const auto hookSnap = RenderHooks::instance().status();

    // 1. General Settings
    [[maybe_unused]] const bool okGeneral = pl::modmenu::ModuleBuilder(kModGeneralId, "Myanmar Unicode: General")
        .modId(mModId)
        .description("Master Myanmar Unicode HarfBuzz shaping & OpenType rendering settings.")
        .defaultEnabled(cfg.enabled)
        .hideInHudEditor(true)
        .config("enableTextRendering", "Enable Myanmar Text Rendering", pl::modmenu::ConfigType::Toggle,
                cfg.enableTextRendering ? "true" : "false")
        .config("defaultFont", "Selected Default Font", pl::modmenu::ConfigType::Radio,
                cfg.defaultFont, buildFontRadioList(cfg.defaultFont, false))
        .config("fontSize", "Font Size", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.fontSize), "8.0", "48.0")
        .config("textScale", "Text Scale", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.textScale), "0.5", "2.5")
        .config("lineSpacing", "Line Spacing", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.lineSpacing), "0.8", "2.5")
        .config("horizontalOffset", "Horizontal Offset", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.horizontalOffset), "-10.0", "10.0")
        .config("verticalOffset", "Vertical Offset", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.verticalOffset), "-10.0", "10.0")
        .config("renderShadow", "Text Drop Shadow", pl::modmenu::ConfigType::Toggle,
                cfg.renderShadow ? "true" : "false")
        .config("zawgyiAutoConvert", "Zawgyi Auto-Convert", pl::modmenu::ConfigType::Toggle,
                cfg.zawgyiAutoConvert ? "true" : "false")
        .config("resetGeneral", "Reset General Settings", pl::modmenu::ConfigType::Toggle, "false")
        .onToggle([this](std::string_view, bool enabled) {
            if (!mConfig) return;
            mConfig->enabled = enabled;
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "enableTextRendering") mConfig->enableTextRendering = parseBoolStr(val, mConfig->enableTextRendering);
            else if (key == "defaultFont") mConfig->defaultFont = std::string(val);
            else if (key == "fontSize") mConfig->fontSize = parseFloatStr(val, mConfig->fontSize);
            else if (key == "textScale") mConfig->textScale = parseFloatStr(val, mConfig->textScale);
            else if (key == "lineSpacing") mConfig->lineSpacing = parseFloatStr(val, mConfig->lineSpacing);
            else if (key == "horizontalOffset") mConfig->horizontalOffset = parseFloatStr(val, mConfig->horizontalOffset);
            else if (key == "verticalOffset") mConfig->verticalOffset = parseFloatStr(val, mConfig->verticalOffset);
            else if (key == "renderShadow") mConfig->renderShadow = parseBoolStr(val, mConfig->renderShadow);
            else if (key == "zawgyiAutoConvert") mConfig->zawgyiAutoConvert = parseBoolStr(val, mConfig->zawgyiAutoConvert);
            else if (key == "resetGeneral" && parseBoolStr(val, false)) {
                ModConfig def;
                mConfig->enabled = def.enabled;
                mConfig->enableTextRendering = def.enableTextRendering;
                mConfig->defaultFont = def.defaultFont;
                mConfig->fontSize = def.fontSize;
                mConfig->textScale = def.textScale;
                mConfig->lineSpacing = def.lineSpacing;
                mConfig->horizontalOffset = def.horizontalOffset;
                mConfig->verticalOffset = def.verticalOffset;
                mConfig->renderShadow = def.renderShadow;
                mConfig->zawgyiAutoConvert = def.zawgyiAutoConvert;
                if (mOnClearCache) mOnClearCache();
                if (mOnConfigChanged) mOnConfigChanged(*mConfig);
                refreshDynamicMenus();
                return;
            }
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .registerModule();

    // 2. Chat Settings
    [[maybe_unused]] const bool okChat = pl::modmenu::ModuleBuilder(kModChatId, "Myanmar Unicode: Chat")
        .modId(mModId)
        .description("Controls Myanmar chat message rendering, IME input, player names, and chat font.")
        .defaultEnabled(cfg.enableChatRendering)
        .hideInHudEditor(true)
        .config("enableChatInput", "Enable Chat Input Support", pl::modmenu::ConfigType::Toggle,
                cfg.enableChatInput ? "true" : "false")
        .config("enableChatMessages", "Enable Chat Message Rendering", pl::modmenu::ConfigType::Toggle,
                cfg.enableChatMessages ? "true" : "false")
        .config("enableChatPlayerNames", "Enable Chat Player Names", pl::modmenu::ConfigType::Toggle,
                cfg.enableChatPlayerNames ? "true" : "false")
        .config("enableChatHistory", "Enable Chat History", pl::modmenu::ConfigType::Toggle,
                cfg.enableChatHistory ? "true" : "false")
        .config("chatFont", "Chat Font Selection", pl::modmenu::ConfigType::Radio,
                cfg.chatFont.empty() ? "Inherit Default" : cfg.chatFont,
                buildFontRadioList(cfg.chatFont, true))
        .config("chatFontSize", "Chat Font Size", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.chatFontSize), "8.0", "48.0")
        .config("chatLineSpacing", "Chat Line Spacing", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.chatLineSpacing), "0.8", "2.5")
        .onToggle([this](std::string_view, bool enabled) {
            if (!mConfig) return;
            mConfig->enableChatRendering = enabled;
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "enableChatInput") mConfig->enableChatInput = parseBoolStr(val, mConfig->enableChatInput);
            else if (key == "enableChatMessages") mConfig->enableChatMessages = parseBoolStr(val, mConfig->enableChatMessages);
            else if (key == "enableChatPlayerNames") mConfig->enableChatPlayerNames = parseBoolStr(val, mConfig->enableChatPlayerNames);
            else if (key == "enableChatHistory") mConfig->enableChatHistory = parseBoolStr(val, mConfig->enableChatHistory);
            else if (key == "chatFont") mConfig->chatFont = (val == "Inherit Default") ? "" : std::string(val);
            else if (key == "chatFontSize") mConfig->chatFontSize = parseFloatStr(val, mConfig->chatFontSize);
            else if (key == "chatLineSpacing") mConfig->chatLineSpacing = parseFloatStr(val, mConfig->chatLineSpacing);
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .registerModule();

    // 3. Item Settings
    [[maybe_unused]] const bool okItems = pl::modmenu::ModuleBuilder(kModItemsId, "Myanmar Unicode: Items")
        .modId(mModId)
        .description("Controls Myanmar rendering for item names, descriptions, and hover tooltips.")
        .defaultEnabled(cfg.enableItemRendering)
        .hideInHudEditor(true)
        .config("enableItemNames", "Enable Item Names", pl::modmenu::ConfigType::Toggle,
                cfg.enableItemNames ? "true" : "false")
        .config("enableItemDescriptions", "Enable Item Descriptions", pl::modmenu::ConfigType::Toggle,
                cfg.enableItemDescriptions ? "true" : "false")
        .config("enableItemTooltips", "Enable Item Tooltips", pl::modmenu::ConfigType::Toggle,
                cfg.enableItemTooltips ? "true" : "false")
        .config("itemFont", "Item Font Selection", pl::modmenu::ConfigType::Radio,
                cfg.itemFont.empty() ? "Inherit Default" : cfg.itemFont,
                buildFontRadioList(cfg.itemFont, true))
        .config("itemFontSize", "Item Font Size", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.itemFontSize), "8.0", "48.0")
        .onToggle([this](std::string_view, bool enabled) {
            if (!mConfig) return;
            mConfig->enableItemRendering = enabled;
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "enableItemNames") mConfig->enableItemNames = parseBoolStr(val, mConfig->enableItemNames);
            else if (key == "enableItemDescriptions") mConfig->enableItemDescriptions = parseBoolStr(val, mConfig->enableItemDescriptions);
            else if (key == "enableItemTooltips") mConfig->enableItemTooltips = parseBoolStr(val, mConfig->enableItemTooltips);
            else if (key == "itemFont") mConfig->itemFont = (val == "Inherit Default") ? "" : std::string(val);
            else if (key == "itemFontSize") mConfig->itemFontSize = parseFloatStr(val, mConfig->itemFontSize);
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .registerModule();

    // 4. Other Screens Settings (All UI Screens)
    [[maybe_unused]] const bool okScreens = pl::modmenu::ModuleBuilder(kModScreensId, "Myanmar Unicode: All Screens")
        .modId(mModId)
        .description("Controls Myanmar rendering across Main Menu, Play, Worlds, Create/Edit World, Inventory, Settings, Marketplace & Dialogs.")
        .defaultEnabled(cfg.enableOtherScreensRendering)
        .hideInHudEditor(true)
        .config("enableMainMenuText", "Enable Main Menu Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableMainMenuText ? "true" : "false")
        .config("enablePlayScreenText", "Enable Play Screen Text", pl::modmenu::ConfigType::Toggle,
                cfg.enablePlayScreenText ? "true" : "false")
        .config("enableWorldScreenText", "Enable World Screen Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableWorldScreenText ? "true" : "false")
        .config("enableCreateWorldText", "Enable Create World Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableCreateWorldText ? "true" : "false")
        .config("enableEditWorldText", "Enable Edit World Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableEditWorldText ? "true" : "false")
        .config("enableInventoryText", "Enable Inventory Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableInventoryText ? "true" : "false")
        .config("enableCraftingText", "Enable Crafting Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableCraftingText ? "true" : "false")
        .config("enableGameSettingsText", "Enable Game Settings Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableGameSettingsText ? "true" : "false")
        .config("enableMarketplaceText", "Enable Marketplace Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableMarketplaceText ? "true" : "false")
        .config("enableDialogPopupText", "Enable Dialog / Popup Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableDialogPopupText ? "true" : "false")
        .config("enableOtherGameUiText", "Enable Other Game UI Text", pl::modmenu::ConfigType::Toggle,
                cfg.enableOtherGameUiText ? "true" : "false")
        .config("otherScreenFont", "Other Screen Font Selection", pl::modmenu::ConfigType::Radio,
                cfg.otherScreenFont.empty() ? "Inherit Default" : cfg.otherScreenFont,
                buildFontRadioList(cfg.otherScreenFont, true))
        .config("otherScreenFontSize", "Other Screen Font Size", pl::modmenu::ConfigType::SliderFloat,
                std::to_string(cfg.otherScreenFontSize), "8.0", "48.0")
        .onToggle([this](std::string_view, bool enabled) {
            if (!mConfig) return;
            mConfig->enableOtherScreensRendering = enabled;
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "enableMainMenuText") mConfig->enableMainMenuText = parseBoolStr(val, mConfig->enableMainMenuText);
            else if (key == "enablePlayScreenText") mConfig->enablePlayScreenText = parseBoolStr(val, mConfig->enablePlayScreenText);
            else if (key == "enableWorldScreenText") mConfig->enableWorldScreenText = parseBoolStr(val, mConfig->enableWorldScreenText);
            else if (key == "enableCreateWorldText") mConfig->enableCreateWorldText = parseBoolStr(val, mConfig->enableCreateWorldText);
            else if (key == "enableEditWorldText") mConfig->enableEditWorldText = parseBoolStr(val, mConfig->enableEditWorldText);
            else if (key == "enableInventoryText") mConfig->enableInventoryText = parseBoolStr(val, mConfig->enableInventoryText);
            else if (key == "enableCraftingText") mConfig->enableCraftingText = parseBoolStr(val, mConfig->enableCraftingText);
            else if (key == "enableGameSettingsText") mConfig->enableGameSettingsText = parseBoolStr(val, mConfig->enableGameSettingsText);
            else if (key == "enableMarketplaceText") mConfig->enableMarketplaceText = parseBoolStr(val, mConfig->enableMarketplaceText);
            else if (key == "enableDialogPopupText") mConfig->enableDialogPopupText = parseBoolStr(val, mConfig->enableDialogPopupText);
            else if (key == "enableOtherGameUiText") mConfig->enableOtherGameUiText = parseBoolStr(val, mConfig->enableOtherGameUiText);
            else if (key == "otherScreenFont") mConfig->otherScreenFont = (val == "Inherit Default") ? "" : std::string(val);
            else if (key == "otherScreenFontSize") mConfig->otherScreenFontSize = parseFloatStr(val, mConfig->otherScreenFontSize);
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .registerModule();

    // 5. Font Manager Module (Interactive Overlay + Path Import + Font Delete)
    [[maybe_unused]] const bool okFonts = pl::modmenu::ModuleBuilder(kModFontsId, "Myanmar Unicode: Font Manager")
        .modId(mModId)
        .description("Toggle to open the touch Font Browser & Preview overlay, or import/delete TTF/OTF fonts.")
        .defaultEnabled(mFontOverlayOpen.load(std::memory_order_acquire))
        .hideInHudEditor(true)
        .config("lastImportPath", "Font File Path (.ttf/.otf)", pl::modmenu::ConfigType::Text,
                cfg.lastImportPath)
        .config("importNow", "Import Font From Path", pl::modmenu::ConfigType::Toggle, "false")
        .config("selectDefaultFont", "Select Default Font", pl::modmenu::ConfigType::Radio,
                cfg.defaultFont, buildFontRadioList(cfg.defaultFont, false))
        .config("resetDefaultFont", "Reset to Noto Sans Myanmar", pl::modmenu::ConfigType::Toggle, "false")
        .config("deleteSelectedFont", "Delete Selected Custom Font", pl::modmenu::ConfigType::Toggle, "false")
        .onToggle([this](std::string_view, bool enabled) {
            setFontOverlayOpen(enabled);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "lastImportPath") {
                mConfig->lastImportPath = std::string(val);
                if (mOnConfigChanged) mOnConfigChanged(*mConfig);
            } else if (key == "importNow" && parseBoolStr(val, false)) {
                triggerImportFromPath(mConfig->lastImportPath);
            } else if (key == "selectDefaultFont") {
                applySelectedFontForTarget("default", std::string(val));
            } else if (key == "resetDefaultFont" && parseBoolStr(val, false)) {
                applySelectedFontForTarget("default", std::string(kDefaultFontFilename));
            } else if (key == "deleteSelectedFont" && parseBoolStr(val, false)) {
                triggerDeleteFont(mConfig->defaultFont);
            }
        })
        .registerModule();

    // 6. Advanced & Diagnostics Module
    [[maybe_unused]] const bool okAdvanced = pl::modmenu::ModuleBuilder(kModAdvancedId, "Myanmar Unicode: Advanced")
        .modId(mModId)
        .description("Version: 0.1.0 | HarfBuzz + FreeType diagnostics, cache controls, and full reset.")
        .defaultEnabled(cfg.debugLogging)
        .hideInHudEditor(true)
        .config("glyphCacheCapacity", "Glyph Cache Capacity", pl::modmenu::ConfigType::SliderInt,
                std::to_string(cfg.glyphCacheCapacity), "256", "16384")
        .config("preferTessellatorBatching", "Tessellator Quad Batching", pl::modmenu::ConfigType::Toggle,
                cfg.preferTessellatorBatching ? "true" : "false")
        .config("clearFontCache", "Clear Font & Shaping Cache", pl::modmenu::ConfigType::Toggle, "false")
        .config("rebuildGlyphAtlas", "Rebuild Glyph Cache", pl::modmenu::ConfigType::Toggle, "false")
        .config("resetAllSettings", "Reset All Settings to Default", pl::modmenu::ConfigType::Toggle, "false")
        .config("statusVersion", "Mod Version", pl::modmenu::ConfigType::Text, std::string(kModVersion))
        .config("statusEngine", "Engine & Hook Status", pl::modmenu::ConfigType::Text,
                compatibilityLabel(hookSnap) + " [" + hookSnap.detectedMcVersion + "]")
        .config("statusFont", "Active Font", pl::modmenu::ConfigType::Text, cfg.defaultFont)
        .onToggle([this](std::string_view, bool enabled) {
            if (!mConfig) return;
            mConfig->debugLogging = enabled;
            if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
            if (!mConfig) return;
            if (key == "glyphCacheCapacity") {
                mConfig->glyphCacheCapacity = parseIntStr(val, mConfig->glyphCacheCapacity);
                if (mOnConfigChanged) mOnConfigChanged(*mConfig);
            } else if (key == "preferTessellatorBatching") {
                mConfig->preferTessellatorBatching = parseBoolStr(val, mConfig->preferTessellatorBatching);
                if (mOnConfigChanged) mOnConfigChanged(*mConfig);
            } else if ((key == "clearFontCache" || key == "rebuildGlyphAtlas") && parseBoolStr(val, false)) {
                if (mOnClearCache) mOnClearCache();
            } else if (key == "resetAllSettings" && parseBoolStr(val, false)) {
                const auto preservedImports = mConfig->importedFonts;
                *mConfig = ModConfig{};
                mConfig->importedFonts = preservedImports;
                if (mOnClearCache) mOnClearCache();
                if (mOnConfigChanged) mOnConfigChanged(*mConfig);
                refreshDynamicMenus();
            }
        })
        .registerModule();

    mMenusRegistered.store(true, std::memory_order_release);
}

void ModSettings::unregisterMenus() {
    setFontOverlayOpen(false);
    if (!mMenusRegistered.exchange(false, std::memory_order_acq_rel)) return;
    pl::modmenu::unregisterModule(kModGeneralId);
    pl::modmenu::unregisterModule(kModChatId);
    pl::modmenu::unregisterModule(kModItemsId);
    pl::modmenu::unregisterModule(kModScreensId);
    pl::modmenu::unregisterModule(kModFontsId);
    pl::modmenu::unregisterModule(kModAdvancedId);
}

void ModSettings::refreshDynamicMenus() {
    if (mMenusRegistered.load(std::memory_order_acquire)) {
        registerMenus();
        if (mFontOverlayOpen.load(std::memory_order_acquire)) {
            rebuildOverlayLayoutAndDraw();
        }
    }
}

void ModSettings::setFontOverlayOpen(bool open) {
    mFontOverlayOpen.store(open, std::memory_order_release);
    if (!open) {
        pl::modmenu::submitDrawCommands(kModFontsId, {});
        std::lock_guard<std::mutex> lock(mMutex);
        mOverlayButtons.clear();
        return;
    }
    if (mFontManager) {
        std::lock_guard<std::mutex> lock(mMutex);
        mInstalledCache = mFontManager->listInstalledFonts();
        mScannedCache = mFontManager->scanExternalFonts();
        mSelectedInstalledIdx = 0;
        mSelectedExternalIdx = 0;
    }
    rebuildOverlayLayoutAndDraw();
}

void ModSettings::applySelectedFontForTarget(const std::string &target, const std::string &fontName) {
    if (!mConfig) return;
    if (target == "default") mConfig->defaultFont = fontName;
    else if (target == "chat") mConfig->chatFont = fontName;
    else if (target == "item") mConfig->itemFont = fontName;
    else if (target == "screens") mConfig->otherScreenFont = fontName;

    if (mOnClearCache) mOnClearCache();
    if (mOnConfigChanged) mOnConfigChanged(*mConfig);
    refreshDynamicMenus();
}

void ModSettings::triggerImportFromPath(const std::string &path) {
    if (!mFontManager || !mConfig) return;
    if (path.empty()) {
        std::lock_guard<std::mutex> lock(mMutex);
        mStatusBanner = "Enter a .ttf or .otf path first, or select a scanned file below.";
        rebuildOverlayLayoutAndDraw();
        return;
    }

    std::string importedName;
    std::string err;
    if (mFontManager->importFont(path, importedName, err)) {
        if (std::find(mConfig->importedFonts.begin(), mConfig->importedFonts.end(), importedName) ==
            mConfig->importedFonts.end()) {
            mConfig->importedFonts.push_back(importedName);
        }
        mConfig->defaultFont = importedName;
        if (mOnClearCache) mOnClearCache();
        if (mOnConfigChanged) mOnConfigChanged(*mConfig);
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mInstalledCache = mFontManager->listInstalledFonts();
            mStatusBanner = "Imported & selected: " + importedName;
        }
        refreshDynamicMenus();
    } else {
        std::lock_guard<std::mutex> lock(mMutex);
        mStatusBanner = "Import failed: " + err;
        if (mFontOverlayOpen.load(std::memory_order_acquire)) {
            rebuildOverlayLayoutAndDraw();
        }
    }
}

void ModSettings::triggerDeleteFont(const std::string &fontName) {
    if (!mFontManager || !mConfig) return;
    std::string err;
    if (!mFontManager->deleteFont(fontName, err)) {
        std::lock_guard<std::mutex> lock(mMutex);
        mStatusBanner = err;
        if (mFontOverlayOpen.load(std::memory_order_acquire)) {
            rebuildOverlayLayoutAndDraw();
        }
        return;
    }

    mConfig->importedFonts.erase(
        std::remove(mConfig->importedFonts.begin(), mConfig->importedFonts.end(), fontName),
        mConfig->importedFonts.end());

    if (mConfig->defaultFont == fontName) mConfig->defaultFont = std::string(kDefaultFontFilename);
    if (mConfig->chatFont == fontName) mConfig->chatFont.clear();
    if (mConfig->itemFont == fontName) mConfig->itemFont.clear();
    if (mConfig->otherScreenFont == fontName) mConfig->otherScreenFont.clear();

    if (mOnClearCache) mOnClearCache();
    if (mOnConfigChanged) mOnConfigChanged(*mConfig);
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mInstalledCache = mFontManager->listInstalledFonts();
        mSelectedInstalledIdx = 0;
        mStatusBanner = "Deleted font: " + fontName;
    }
    refreshDynamicMenus();
}

bool ModSettings::handleTouchEvent(int action, float x, float y) {
    if (!mFontOverlayOpen.load(std::memory_order_acquire)) return false;
    // Android MotionEvent::ACTION_UP == 1
    if (action != 1) return false;

    std::function<void()> pendingAction;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (const auto &btn : mOverlayButtons) {
            if (x >= btn.x && x <= btn.x + btn.w && y >= btn.y && y <= btn.y + btn.h) {
                pendingAction = btn.action;
                break;
            }
        }
    }
    if (pendingAction) {
        pendingAction();
        return true;
    }
    return false;
}

void ModSettings::renderFontOverlay() {
    if (mFontOverlayOpen.load(std::memory_order_acquire)) {
        rebuildOverlayLayoutAndDraw();
    }
}

void ModSettings::rebuildOverlayLayoutAndDraw() {
    if (!mFontOverlayOpen.load(std::memory_order_acquire)) return;

    std::lock_guard<std::mutex> lock(mMutex);
    mOverlayButtons.clear();
    std::vector<pl::modmenu::DrawCommand> cmds;

    auto addRect = [&](float x, float y, float w, float h, uint32_t color) {
        pl::modmenu::DrawCommand c{};
        c.type = pl::modmenu::DrawCommandType::RectFilled;
        c.x = x;
        c.y = y;
        c.w = w;
        c.h = h;
        c.color = color;
        cmds.push_back(std::move(c));
    };

    auto addText = [&](float x, float y, float size, uint32_t color, std::string text,
                       std::string fontId = "") {
        pl::modmenu::DrawCommand c{};
        c.type = pl::modmenu::DrawCommandType::Text;
        c.x = x;
        c.y = y;
        c.size = size;
        c.color = color;
        c.text = std::move(text);
        c.fontId = std::move(fontId);
        cmds.push_back(std::move(c));
    };

    auto addButton = [&](float x, float y, float w, float h, uint32_t bg, const std::string &label,
                         std::function<void()> fn) {
        addRect(x, y, w, h, bg);
        addText(x + 12.0f, y + h * 0.62f, 16.0f, 0xFFFFFFFF, label);
        mOverlayButtons.push_back(TouchButton{x, y, w, h, std::move(fn)});
    };

    constexpr float kPanelX = 48.0f;
    constexpr float kPanelY = 40.0f;
    constexpr float kPanelW = 680.0f;
    constexpr float kPanelH = 440.0f;

    addRect(kPanelX, kPanelY, kPanelW, kPanelH, 0xE611161C);
    addText(kPanelX + 20.0f, kPanelY + 34.0f, 20.0f, 0xFFFFFFFF,
            "Myanmar Font Manager & Preview");

    addButton(kPanelX + kPanelW - 104.0f, kPanelY + 12.0f, 88.0f, 34.0f, 0xFF991B1B, "Close", [this]() {
        setFontOverlayOpen(false);
        pl::modmenu::setModuleEnabled(kModFontsId, false);
    });

    std::string activeInstalledName = std::string(kDefaultFontFilename);
    std::string activePreviewId = fontPreviewKey(activeInstalledName);
    if (!mInstalledCache.empty()) {
        mSelectedInstalledIdx = std::clamp(mSelectedInstalledIdx, 0, static_cast<int>(mInstalledCache.size()) - 1);
        const auto &meta = mInstalledCache[mSelectedInstalledIdx];
        activeInstalledName = meta.fileName;
        activePreviewId = fontPreviewKey(meta.fileName);
        addText(kPanelX + 20.0f, kPanelY + 74.0f, 15.0f, 0xFF94A3B8,
                "Installed (" + std::to_string(mSelectedInstalledIdx + 1) + "/" +
                    std::to_string(mInstalledCache.size()) + "): " + meta.familyName + " (" + meta.fileName + ")");
    }

    // Live Myanmar Preview Card rendered with the actual selected font
    addRect(kPanelX + 20.0f, kPanelY + 90.0f, kPanelW - 40.0f, 64.0f, 0xFF1E293B);
    addText(kPanelX + 32.0f, kPanelY + 130.0f, 18.0f, 0xFFF8FAFC, kSamplePreviewText, activePreviewId);

    // Installed font actions
    addButton(kPanelX + 20.0f, kPanelY + 168.0f, 92.0f, 36.0f, 0xFF334155, "Prev Font", [this]() {
        {
            std::lock_guard<std::mutex> l(mMutex);
            if (!mInstalledCache.empty()) {
                mSelectedInstalledIdx = (mSelectedInstalledIdx - 1 + static_cast<int>(mInstalledCache.size())) %
                                        static_cast<int>(mInstalledCache.size());
            }
        }
        rebuildOverlayLayoutAndDraw();
    });
    addButton(kPanelX + 120.0f, kPanelY + 168.0f, 92.0f, 36.0f, 0xFF334155, "Next Font", [this]() {
        {
            std::lock_guard<std::mutex> l(mMutex);
            if (!mInstalledCache.empty()) {
                mSelectedInstalledIdx = (mSelectedInstalledIdx + 1) % static_cast<int>(mInstalledCache.size());
            }
        }
        rebuildOverlayLayoutAndDraw();
    });
    addButton(kPanelX + 220.0f, kPanelY + 168.0f, 118.0f, 36.0f, 0xFF047857, "Set Default", [this, activeInstalledName]() {
        applySelectedFontForTarget("default", activeInstalledName);
    });
    addButton(kPanelX + 346.0f, kPanelY + 168.0f, 96.0f, 36.0f, 0xFF1D4ED8, "Set Chat", [this, activeInstalledName]() {
        applySelectedFontForTarget("chat", activeInstalledName);
    });
    addButton(kPanelX + 450.0f, kPanelY + 168.0f, 96.0f, 36.0f, 0xFF1D4ED8, "Set Item", [this, activeInstalledName]() {
        applySelectedFontForTarget("item", activeInstalledName);
    });
    addButton(kPanelX + 554.0f, kPanelY + 168.0f, 106.0f, 36.0f, 0xFFB91C1C, "Delete", [this, activeInstalledName]() {
        triggerDeleteFont(activeInstalledName);
    });

    // External storage TTF/OTF scanner section
    addText(kPanelX + 20.0f, kPanelY + 236.0f, 15.0f, 0xFF94A3B8,
            "Scanned Android Fonts (/sdcard/Fonts, /sdcard/Download, <data>/import):");
    if (mScannedCache.empty()) {
        addText(kPanelX + 20.0f, kPanelY + 266.0f, 14.0f, 0xFF64748B,
                "No external .ttf/.otf files found. Place fonts in /sdcard/Download or enter path in Mod Menu.");
    } else {
        mSelectedExternalIdx = std::clamp(mSelectedExternalIdx, 0, static_cast<int>(mScannedCache.size()) - 1);
        const auto &cand = mScannedCache[mSelectedExternalIdx];
        addText(kPanelX + 20.0f, kPanelY + 266.0f, 15.0f, 0xFFE2E8F0,
                "[" + std::to_string(mSelectedExternalIdx + 1) + "/" + std::to_string(mScannedCache.size()) + "] " +
                    cand.fullPath.string());
        addButton(kPanelX + 20.0f, kPanelY + 286.0f, 110.0f, 36.0f, 0xFF334155, "Prev File", [this]() {
            {
                std::lock_guard<std::mutex> l(mMutex);
                if (!mScannedCache.empty()) {
                    mSelectedExternalIdx = (mSelectedExternalIdx - 1 + static_cast<int>(mScannedCache.size())) %
                                           static_cast<int>(mScannedCache.size());
                }
            }
            rebuildOverlayLayoutAndDraw();
        });
        addButton(kPanelX + 140.0f, kPanelY + 286.0f, 110.0f, 36.0f, 0xFF334155, "Next File", [this]() {
            {
                std::lock_guard<std::mutex> l(mMutex);
                if (!mScannedCache.empty()) {
                    mSelectedExternalIdx = (mSelectedExternalIdx + 1) % static_cast<int>(mScannedCache.size());
                }
            }
            rebuildOverlayLayoutAndDraw();
        });
        const auto chosenPath = cand.fullPath.string();
        addButton(kPanelX + 260.0f, kPanelY + 286.0f, 160.0f, 36.0f, 0xFF047857, "Import & Use", [this, chosenPath]() {
            triggerImportFromPath(chosenPath);
        });
    }

    addButton(kPanelX + 20.0f, kPanelY + 340.0f, 148.0f, 36.0f, 0xFF475569, "Rescan Storage", [this]() {
        if (mFontManager) {
            std::lock_guard<std::mutex> l(mMutex);
            mScannedCache = mFontManager->scanExternalFonts();
            mSelectedExternalIdx = 0;
            mStatusBanner = "Found " + std::to_string(mScannedCache.size()) + " external font(s).";
        }
        rebuildOverlayLayoutAndDraw();
    });

    addButton(kPanelX + 180.0f, kPanelY + 340.0f, 180.0f, 36.0f, 0xFF475569, "Reset Noto Default", [this]() {
        applySelectedFontForTarget("default", std::string(kDefaultFontFilename));
    });

    addText(kPanelX + 20.0f, kPanelY + 412.0f, 14.0f, 0xFF38BDF8, "Status: " + mStatusBanner);
    pl::modmenu::submitDrawCommands(kModFontsId, cmds);
}

} // namespace myanmar_unicode
