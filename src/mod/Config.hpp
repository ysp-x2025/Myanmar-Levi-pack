#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>
#include <pl/Config.hpp>

namespace myanmar_unicode {

inline constexpr int kConfigSchemaVersion = 1;
inline constexpr std::string_view kModId = "myanmar_unicode";
inline constexpr std::string_view kModName = "Myanmar Unicode Support";
inline constexpr std::string_view kModAuthor = "MyanmarMod";
inline constexpr std::string_view kModVersion = "0.1.0";
inline constexpr std::string_view kDefaultFontFilename = "NotoSansMyanmar-Regular.ttf";

struct ModConfig {
    int version = kConfigSchemaVersion;

    // General Settings
    bool enabled = true;
    bool enableTextRendering = true;
    std::string defaultFont = "NotoSansMyanmar-Regular.ttf";
    float fontSize = 16.0f;
    float textScale = 1.0f;
    float lineSpacing = 1.15f;
    float horizontalOffset = 0.0f;
    float verticalOffset = 0.0f;
    bool renderShadow = true;
    bool zawgyiAutoConvert = false;

    // Chat Settings
    bool enableChatRendering = true;
    bool enableChatInput = true;
    bool enableChatMessages = true;
    bool enableChatPlayerNames = true;
    bool enableChatHistory = true;
    std::string chatFont = "";
    float chatFontSize = 15.0f;
    float chatLineSpacing = 1.15f;

    // Item & Gameplay Text Settings
    bool enableItemRendering = true;
    bool enableItemNames = true;
    bool enableItemDescriptions = true;
    bool enableItemTooltips = true;
    std::string itemFont = "";
    float itemFontSize = 14.0f;

    // Other Screens Settings (Main Menu, Play, Worlds, Create/Edit World, Inventory, Marketplace, Settings, Dialogs)
    bool enableOtherScreensRendering = true;
    bool enableMainMenuText = true;
    bool enablePlayScreenText = true;
    bool enableWorldScreenText = true;
    bool enableCreateWorldText = true;
    bool enableEditWorldText = true;
    bool enableInventoryText = true;
    bool enableCraftingText = true;
    bool enableGameSettingsText = true;
    bool enableMarketplaceText = true;
    bool enableDialogPopupText = true;
    bool enableOtherGameUiText = true;
    std::string otherScreenFont = "";
    float otherScreenFontSize = 15.0f;

    // Font Management Persistence
    std::vector<std::string> importedFonts{};
    std::string lastImportPath = "";

    // Advanced Settings
    bool debugLogging = false;
    int glyphCacheCapacity = 2048;
    bool preferTessellatorBatching = true;
};

nlohmann::json makeDefaultConfigJson();
nlohmann::json makeConfigSchemaJson();

// Validates, clamps ranges, and migrates older config payloads safely.
ModConfig sanitizeConfig(const ModConfig &input);
ModConfig parseAndMigrateConfigJson(const nlohmann::json &rawJson, bool *wasMigratedOrRepaired = nullptr);

} // namespace myanmar_unicode

template <>
struct pl::config::Schema<myanmar_unicode::ModConfig> {
    static constexpr std::string_view title = "Myanmar Unicode Support Config";
    static constexpr std::string_view description =
        "Configuration for Myanmar Unicode HarfBuzz shaping, OpenType rendering, chat, items, screens, and fonts.";

    static constexpr FieldSchema field(std::string_view name) {
        if (name == "version")
            return {.title = "Config Schema Version", .readOnly = true};
        if (name == "enabled")
            return {.title = "Enable Myanmar Unicode", .description = "Master toggle for Myanmar Unicode support."};
        if (name == "enableTextRendering")
            return {.title = "Enable Myanmar Text Rendering", .description = "Enables HarfBuzz + OpenType rendering across supported UI screens."};
        if (name == "defaultFont")
            return {.title = "Selected Default Font", .description = "Active default TTF/OTF font filename."};
        if (name == "fontSize")
            return {.title = "Font Size", .description = "Base rasterization size in logical pixels.", .minimum = 8.0, .maximum = 48.0};
        if (name == "textScale")
            return {.title = "Text Scale", .description = "Global Myanmar glyph scale multiplier.", .minimum = 0.5, .maximum = 2.5};
        if (name == "lineSpacing")
            return {.title = "Line Spacing", .description = "Line height multiplier for wrapped Myanmar text.", .minimum = 0.8, .maximum = 2.5};
        if (name == "horizontalOffset")
            return {.title = "Horizontal Offset", .description = "Horizontal baseline adjustment in UI units.", .minimum = -10.0, .maximum = 10.0};
        if (name == "verticalOffset")
            return {.title = "Vertical Offset", .description = "Vertical baseline adjustment in UI units.", .minimum = -10.0, .maximum = 10.0};
        if (name == "renderShadow")
            return {.title = "Text Drop Shadow", .description = "Draws Minecraft-style drop shadow behind Myanmar glyphs."};
        if (name == "zawgyiAutoConvert")
            return {.title = "Zawgyi Auto-Convert", .description = "Detects legacy Zawgyi encoding and normalizes it to Unicode before shaping."};
        if (name == "enableChatRendering")
            return {.title = "Enable Chat Myanmar Rendering", .description = "Master toggle for chat message and chat screen rendering."};
        if (name == "enableChatInput")
            return {.title = "Enable Chat Input Support", .description = "Preserves Android IME Myanmar Unicode input in chat and text boxes."};
        if (name == "enableChatMessages")
            return {.title = "Enable Chat Message Rendering", .description = "Shapes incoming and outgoing chat messages."};
        if (name == "enableChatPlayerNames")
            return {.title = "Enable Chat Player Names", .description = "Shapes player display names containing Myanmar Unicode."};
        if (name == "enableChatHistory")
            return {.title = "Enable Chat History", .description = "Shapes historical chat lines in the chat screen."};
        if (name == "chatFont")
            return {.title = "Chat Font Selection", .description = "Optional font override for chat (empty uses default font)."};
        if (name == "chatFontSize")
            return {.title = "Chat Font Size", .minimum = 8.0, .maximum = 48.0};
        if (name == "chatLineSpacing")
            return {.title = "Chat Line Spacing", .minimum = 0.8, .maximum = 2.5};
        if (name == "enableItemRendering")
            return {.title = "Enable Item Myanmar Rendering", .description = "Master toggle for item names, descriptions, and tooltips."};
        if (name == "enableItemNames")
            return {.title = "Enable Item Names"};
        if (name == "enableItemDescriptions")
            return {.title = "Enable Item Descriptions"};
        if (name == "enableItemTooltips")
            return {.title = "Enable Item Tooltips"};
        if (name == "itemFont")
            return {.title = "Item Font Selection", .description = "Optional font override for item text (empty uses default font)."};
        if (name == "itemFontSize")
            return {.title = "Item Font Size", .minimum = 8.0, .maximum = 48.0};
        if (name == "enableOtherScreensRendering")
            return {.title = "Enable Other Screens Myanmar Rendering", .description = "Master toggle for menus, play/world screens, settings, inventory, marketplace, and dialogs."};
        if (name == "enableMainMenuText")
            return {.title = "Enable Main Menu Text"};
        if (name == "enablePlayScreenText")
            return {.title = "Enable Play Screen Text"};
        if (name == "enableWorldScreenText")
            return {.title = "Enable World Screen Text"};
        if (name == "enableCreateWorldText")
            return {.title = "Enable Create World Text"};
        if (name == "enableEditWorldText")
            return {.title = "Enable Edit World Text"};
        if (name == "enableInventoryText")
            return {.title = "Enable Inventory Text"};
        if (name == "enableCraftingText")
            return {.title = "Enable Crafting Text"};
        if (name == "enableGameSettingsText")
            return {.title = "Enable Game Settings Text"};
        if (name == "enableMarketplaceText")
            return {.title = "Enable Marketplace Text"};
        if (name == "enableDialogPopupText")
            return {.title = "Enable Dialog / Popup Text"};
        if (name == "enableOtherGameUiText")
            return {.title = "Enable Other Game UI Text"};
        if (name == "otherScreenFont")
            return {.title = "Other Screen Font Selection"};
        if (name == "otherScreenFontSize")
            return {.title = "Other Screen Font Size", .minimum = 8.0, .maximum = 48.0};
        if (name == "importedFonts")
            return {.title = "Imported Fonts", .description = "List of user-imported TTF/OTF font files stored in the mod data directory."};
        if (name == "lastImportPath")
            return {.title = "Import Font Path", .description = "Filesystem path to a .ttf or .otf font to import."};
        if (name == "debugLogging")
            return {.title = "Enable Debug Logging", .description = "Logs shaping, font loading, and hook diagnostics to Android logcat."};
        if (name == "glyphCacheCapacity")
            return {.title = "Glyph Cache Capacity", .minimum = 256.0, .maximum = 16384.0};
        if (name == "preferTessellatorBatching")
            return {.title = "Prefer Tessellator Batching", .description = "Batches shaped glyph spans via Minecraft Tessellator instead of per-rect draw calls."};
        return {};
    }
};
