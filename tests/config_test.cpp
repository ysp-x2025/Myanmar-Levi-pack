#include "mod/Config.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>

#define TEST_CHECK(cond)                                                                         \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            std::cerr << "TEST FAILED (" << __FILE__ << ":" << __LINE__ << "): " << #cond << '\n'; \
            std::exit(1);                                                                        \
        }                                                                                        \
    } while (false)

using namespace myanmar_unicode;

int main() {
    // 1. Default JSON & Schema generation
    const auto defJson = makeDefaultConfigJson();
    const auto schemaJson = makeConfigSchemaJson();
    TEST_CHECK(defJson["version"] == kConfigSchemaVersion);
    TEST_CHECK(defJson["enabled"] == true);
    TEST_CHECK(defJson["defaultFont"] == "NotoSansMyanmar-Regular.ttf");
    TEST_CHECK(schemaJson["title"] == "Myanmar Unicode Support Config");
    TEST_CHECK(schemaJson["properties"].contains("enableChatRendering"));
    TEST_CHECK(schemaJson["properties"].contains("enablePlayScreenText"));

    // 2. Corrupted / non-object JSON recovery
    {
        bool repaired = false;
        const auto recovered = parseAndMigrateConfigJson(nlohmann::json::array({1, 2, 3}), &repaired);
        TEST_CHECK(repaired);
        TEST_CHECK(recovered.version == kConfigSchemaVersion);
        TEST_CHECK(recovered.enabled == true);
        TEST_CHECK(recovered.defaultFont == "NotoSansMyanmar-Regular.ttf");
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
        TEST_CHECK(migrated);
        TEST_CHECK(cfg.version == kConfigSchemaVersion);
        TEST_CHECK(cfg.enabled == false);
        TEST_CHECK(cfg.enableChatRendering == false);
        TEST_CHECK(cfg.enablePlayScreenText == false);
        TEST_CHECK(cfg.fontSize == 48.0f);
        TEST_CHECK(cfg.textScale == 0.5f);
        TEST_CHECK(cfg.defaultFont == "NotoSansMyanmar-Regular.ttf");
        TEST_CHECK(cfg.importedFonts.size() == 2);
        TEST_CHECK(cfg.importedFonts[0] == "Padauk.ttf");
        TEST_CHECK(cfg.importedFonts[1] == "Pyidaungsu.otf");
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
            TEST_CHECK(file.load());
            file.value().enabled = false;
            file.value().chatFont = "Pyidaungsu.ttf";
            file.value().importedFonts = {"Pyidaungsu.ttf"};
            TEST_CHECK(file.save());
        }

        {
            pl::config::ConfigFile<ModConfig> reloaded(ModConfig{}, cfgPath, schemaPath);
            TEST_CHECK(reloaded.load());
            TEST_CHECK(reloaded.value().enabled == false);
            TEST_CHECK(reloaded.value().chatFont == "Pyidaungsu.ttf");
            TEST_CHECK(reloaded.value().importedFonts.size() == 1);
        }

        std::filesystem::remove_all(tempDir, ec);
    }

    std::cout << "config_test PASSED all Config serialization, clamping, migration & persistence assertions.\n";
    return 0;
}
