#include "font/FontLoader.hpp"
#include "font/FontManager.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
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
    const auto tempRoot = std::filesystem::temp_directory_path() / "myanmar_unicode_font_test";
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot / "data", ec);
    std::filesystem::create_directories(tempRoot / "import_src", ec);

    const auto assetsDir = std::filesystem::path(MYANMAR_TEST_ASSETS_DIR);

    FontManager mgr;
    ModConfig cfg;
    std::string err;
    TEST_CHECK(mgr.initialize(assetsDir, tempRoot / "data", cfg, &err));

    auto fallback = mgr.defaultFallbackFont();
    TEST_CHECK(fallback != nullptr && fallback->isValid());
    TEST_CHECK(fallback->metadata().isDefaultFallback);
    TEST_CHECK(fallback->metadata().hasMyanmarGlyphs);

    // 1. Reject invalid / corrupted font file
    {
        const auto badFont = tempRoot / "import_src" / "broken.ttf";
        std::ofstream out(badFont, std::ios::binary);
        out << "NOT_A_VALID_TRUETYPE_FONT_PAYLOAD_1234567890_PADDING_BYTES_HERE";
        out.close();

        std::string importedName;
        std::string impErr;
        TEST_CHECK(!mgr.importFont(badFont, importedName, impErr));
        TEST_CHECK(!impErr.empty());
    }

    // 2. Reject unsupported extension
    {
        const auto txtFile = tempRoot / "import_src" / "font.txt";
        std::ofstream out(txtFile, std::ios::binary);
        out << "hello";
        out.close();

        std::string importedName;
        std::string impErr;
        TEST_CHECK(!mgr.importFont(txtFile, importedName, impErr));
    }

    // 3. Import a valid TTF copy and verify persistence, selection, glyph caching, and deletion
    {
        const auto srcCopy = tempRoot / "import_src" / "CustomMyanmar.ttf";
        std::filesystem::copy_file(assetsDir / "fonts" / "NotoSansMyanmar-Regular.ttf", srcCopy,
                                   std::filesystem::copy_options::overwrite_existing);

        std::string importedName;
        std::string impErr;
        TEST_CHECK(mgr.importFont(srcCopy, importedName, impErr));
        TEST_CHECK(importedName == "CustomMyanmar.ttf");
        TEST_CHECK(std::filesystem::exists(mgr.userFontsDir() / "CustomMyanmar.ttf"));

        auto custom = mgr.getFontOrDefault("CustomMyanmar.ttf");
        TEST_CHECK(custom != nullptr && custom->metadata().fileName == "CustomMyanmar.ttf");

        // Verify glyph rasterization & cache clearing
        auto g = custom->rasterizeGlyph(custom->hasGlyph(0x1000) ? 1 : 0, 16.0f, false, 256);
        TEST_CHECK(g != nullptr);
        mgr.clearAllGlyphCaches();

        // Protect default fallback from deletion
        std::string delErr;
        TEST_CHECK(!mgr.deleteFont("NotoSansMyanmar-Regular.ttf", delErr));

        // Delete custom font cleanly
        TEST_CHECK(mgr.deleteFont("CustomMyanmar.ttf", delErr));
        TEST_CHECK(!std::filesystem::exists(mgr.userFontsDir() / "CustomMyanmar.ttf"));
        // Fallback still resolves when requesting deleted font
        TEST_CHECK(mgr.getFontOrDefault("CustomMyanmar.ttf") == fallback);
    }

    mgr.shutdown();
    std::filesystem::remove_all(tempRoot, ec);
    std::cout << "font_test PASSED all FontLoader & FontManager assertions.\n";
    return 0;
}
