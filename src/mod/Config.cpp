#include "mod/Config.hpp"
#include <algorithm>
#include <cmath>

namespace myanmar_unicode {

namespace {
float clampFinite(float v, float fallback, float lo, float hi) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}
} // namespace

nlohmann::json makeDefaultConfigJson() {
    return pl::config::defaultJson(ModConfig{});
}

nlohmann::json makeConfigSchemaJson() {
    return pl::config::schema(ModConfig{});
}

ModConfig sanitizeConfig(const ModConfig &input) {
    ModConfig out = input;
    out.version = kConfigSchemaVersion;

    if (out.defaultFont.empty()) {
        out.defaultFont = std::string(kDefaultFontFilename);
    }

    out.fontSize = clampFinite(out.fontSize, 16.0f, 8.0f, 48.0f);
    out.textScale = clampFinite(out.textScale, 1.0f, 0.5f, 2.5f);
    out.lineSpacing = clampFinite(out.lineSpacing, 1.15f, 0.8f, 2.5f);
    out.horizontalOffset = clampFinite(out.horizontalOffset, 0.0f, -10.0f, 10.0f);
    out.verticalOffset = clampFinite(out.verticalOffset, 0.0f, -10.0f, 10.0f);

    out.chatFontSize = clampFinite(out.chatFontSize, 15.0f, 8.0f, 48.0f);
    out.chatLineSpacing = clampFinite(out.chatLineSpacing, 1.15f, 0.8f, 2.5f);

    out.itemFontSize = clampFinite(out.itemFontSize, 14.0f, 8.0f, 48.0f);
    out.otherScreenFontSize = clampFinite(out.otherScreenFontSize, 15.0f, 8.0f, 48.0f);

    out.glyphCacheCapacity = std::clamp(out.glyphCacheCapacity, 256, 16384);

    // Deduplicate imported font entries and drop empty items
    std::vector<std::string> cleaned;
    cleaned.reserve(out.importedFonts.size());
    for (const auto &entry : out.importedFonts) {
        if (entry.empty()) continue;
        if (std::find(cleaned.begin(), cleaned.end(), entry) == cleaned.end()) {
            cleaned.push_back(entry);
        }
    }
    out.importedFonts = std::move(cleaned);
    return out;
}

ModConfig parseAndMigrateConfigJson(const nlohmann::json &rawJson, bool *wasMigratedOrRepaired) {
    bool repaired = false;
    ModConfig defaults;
    if (!rawJson.is_object()) {
        if (wasMigratedOrRepaired) *wasMigratedOrRepaired = true;
        return defaults;
    }

    // Future schema migrations can inspect rawJson["version"] here before merging.
    if (!rawJson.contains("version") || !rawJson["version"].is_number_integer() ||
        rawJson["version"].get<int>() != kConfigSchemaVersion) {
        repaired = true;
    }

    auto merged = pl::reflection::serialize(defaults);
    try {
        merged.merge_patch(rawJson);
    } catch (...) {
        repaired = true;
        merged = pl::reflection::serialize(defaults);
    }
    merged["version"] = kConfigSchemaVersion;

    ModConfig parsed = pl::reflection::deserialize<ModConfig>(merged, defaults);
    ModConfig sanitized = sanitizeConfig(parsed);

    const nlohmann::json serializedJson =
        nlohmann::json::parse(pl::reflection::serialize(sanitized).dump());
    if (serializedJson != rawJson) {
        repaired = true;
    }
    if (wasMigratedOrRepaired) {
        *wasMigratedOrRepaired = repaired;
    }
    return sanitized;
}

} // namespace myanmar_unicode
