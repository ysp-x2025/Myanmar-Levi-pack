#include "mod/Config.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace myanmar_unicode;

int main() {
    // 1. Default JSON & Schema generation
    const auto defJson = makeDefaultConfigJson();
    const auto schemaJson = makeConfigSchemaJson();
    assert(defJson["version"] == kConfigSchemaVersion);
    assert(defJson["enabled"] == true);
    assert(defJson["defaultFont"] == "NotoSansMyanmar-Regular.ttf");
    assert(schemaJson["title"] == "Myanmar Unicode Support Config");
    assert(schemaJson["properties"].contains("enableChatRendering"));
    assert(schemaJson["properties"].contains("enablePlayScreenText"));

    // 2. Corrupted / non-object JSON recovery
    {
        bool repaired = false;
        const auto recovered = parseAndMigrateConfigJson(nlohmann::json::array({1, 2, 3}), &repaired);
        assert(repaired);
        assert(recovered.version == kConfigSchemaVersion);
        assert(recovered.enabled == true);
        assert(recovered.defaultFont == "NotoSansMyanmar-Regular.ttf");
    }

    // 3. Out-of-range clamping & duplicate font list deduplication
    {
        nlohmann::json messy = {
            {"version", 0},
            {"enabled", false},
            {"fontSize", 999.0},
            {"textScale", -5.0},
            {"defaultFont", ""},
            {"enableChatRendering", false},
            {"enablePlayScreenText", false},
            {"importedFonts", {"Padauk.ttf", "", "Padauk.ttf", "Pyidaungsu.otf"}},
        };
        bool migrated = false;
        const auto cfg = parseAndMigrateConfigJson(messy, &migrated);
        assert(migrated);
        assert(cfg.version == kConfigSchemaVersion);
        assert(cfg.enabled == false);
        assert(cfg.enableChatRendering == false);
        assert(cfg.enablePlayScreenText == false);
        assert(cfg.fontSize == 48.0f);
        assert(cfg.textScale == 0.5f);
        assert(cfg.defaultFont == "NotoSansMyanmar-Regular.ttf");
        assert(cfg.importedFonts.size() == 2);
        assert(cfg.importedFonts[0] == "Padauk.ttf");
        assert(cfg.importedFonts[1] == "Pyidaungsu.otf");
    }

    // 4. ConfigFile round-trip save & reload
    {
        const auto tempDir = std::filesystem::temp_directory_path() / "myanmar_unicode_cfg_test";
        std::error_code ec;
        std::filesystem::remove_all(tempDir, ec);
        std::filesystem::create_directories(tempDir, ec);

        const auto cfgPath = tempDir / "config.json";
        const auto schemaPath = tempDir / "config.schema.json";

        {
            pl::config::ConfigFile<ModConfig> file(ModConfig{}, cfgPath, schemaPath);
            assert(file.load());
            file.value().enabled = false;
            file.value().chatFont = "Pyidaungsu.ttf";
            file.value().importedFonts = {"Pyidaungsu.ttf"};
            assert(file.save());
        }

        {
            pl::config::ConfigFile<ModConfig> reloaded(ModConfig{}, cfgPath, schemaPath);
            assert(reloaded.load());
            assert(reloaded.value().enabled == false);
            assert(reloaded.value().chatFont == "Pyidaungsu.ttf");
            assert(reloaded.value().importedFonts.size() == 1);
        }

        std::filesystem::remove_all(tempDir, ec);
    }

    std::cout << "config_test PASSED all Config serialization, clamping, migration & persistence assertions.\n";
    return 0;
}
