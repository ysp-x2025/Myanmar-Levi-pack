#include "font/FontLoader.hpp"
#include "text/MyanmarShaper.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace myanmar_unicode;

namespace {
std::filesystem::path notoFontPath() {
    return std::filesystem::path(MYANMAR_TEST_ASSETS_DIR) / "fonts" / "NotoSansMyanmar-Regular.ttf";
}

void assertAllGlyphsResolved(const ShapedTextBlock &block, const std::string &label) {
    assert(!block.lines.empty());
    std::size_t totalGlyphs = 0;
    for (const auto &line : block.lines) {
        for (const auto &g : line.glyphs) {
            if (g.glyphId == 0) {
                std::cerr << "FAIL: .notdef glyph 0 produced for: " << label << '\n';
                assert(g.glyphId != 0);
            }
            ++totalGlyphs;
        }
        assert(line.width > 0.0f);
    }
    assert(totalGlyphs > 0);
}
} // namespace

int main() {
    FontLoader loader;
    std::string err;
    assert(loader.init(&err));

    auto noto = loader.loadFromFile(notoFontPath(), "NotoSansMyanmar-Regular.ttf", true, &err);
    if (!noto) {
        std::cerr << "Failed to load NotoSansMyanmar-Regular.ttf: " << err << '\n';
        return 1;
    }
    assert(noto->metadata().hasMyanmarGlyphs);
    assert(noto->metadata().supportsKinziAndVirama);

    MyanmarShaper shaper;

    // 1. Required Myanmar test words & complex OpenType clusters
    const std::vector<std::string> phrases = {
        "မင်္ဂလာပါ",
        "မြန်မာဘာသာ",
        "ကွန်ပျူတာ",
        "ကျောင်းသား",
        "ကြိုးစားခြင်း",
        "မြန်မာနိုင်ငံ",
        "စာဖတ်ခြင်း",
        "ဈေးနှုန်း",
        "အင်္ဂလိပ်စာ",
        "ပြည်ထောင်စု",
        "မင်္ဂလာပါ World 123!",
        "§aစိန်ဓား §e[Lv.5] §f- မြန်မာစာ",
    };

    for (const auto &phrase : phrases) {
        assert(MyanmarShaper::containsMyanmarOrExtended(phrase));
        auto block = shaper.shapeText(phrase, noto, noto, 18.0f, 0.0f, 1.15f,
                                      {1.0f, 1.0f, 1.0f, 1.0f}, false, false);
        assert(block != nullptr);
        assertAllGlyphsResolved(*block, phrase);

        // Verify at least the first glyph rasterizes into non-empty spans
        const auto &firstGlyph = block->lines.front().glyphs.front();
        auto raster = noto->rasterizeGlyph(firstGlyph.glyphId, 18.0f, false, 512);
        assert(raster != nullptr);
        assert(!raster->spans.empty());
    }

    // 2. Verify Kinzi + stacked consonant shaping reduces cluster count vs raw codepoints
    {
        const std::string kinziWord = "မင်္ဂလာပါ";
        const auto cps = MyanmarShaper::decodeUtf8Safe(kinziWord);
        auto block = shaper.shapeText(kinziWord, noto, noto, 16.0f, 0.0f, 1.15f,
                                      {1.0f, 1.0f, 1.0f, 1.0f}, false, false);
        assert(block->lines.size() == 1);
        // OpenType GSUB forms Kinzi + stacked Ga ligature so shaped glyph count <= codepoint count
        assert(block->lines[0].glyphs.size() <= cps.size());
    }

    // 3. Verify Minecraft § color & bold formatting preservation
    {
        const auto segs = MyanmarShaper::parseMinecraftFormatting("§cအနီ§lစာသား§rပုံမှန်", {1, 1, 1, 1}, true);
        assert(segs.size() == 3);
        assert(segs[0].text == "အနီ");
        assert(segs[0].color.r > 0.9f && segs[0].color.g < 0.4f);
        assert(segs[1].bold == true);
        assert(segs[2].bold == false);
    }

    // 4. Verify line wrapping splits multi-word Myanmar text into >= 2 lines without losing width
    {
        const std::string longText = "မင်္ဂလာပါ မြန်မာနိုင်ငံ ကွန်ပျူတာ ကျောင်းသားများ အားလုံး ကြိုးစားခြင်းဖြင့် အောင်မြင်ပါစေ";
        auto wrapped = shaper.shapeText(longText, noto, noto, 18.0f, 180.0f, 1.2f,
                                        {1, 1, 1, 1}, false, false);
        assert(wrapped->lines.size() >= 2);
        for (const auto &line : wrapped->lines) {
            assert(line.width <= 210.0f);
        }
    }

    // 5. Verify invalid UTF-8 does not crash and recovers via U+FFFD
    {
        const std::string badUtf8 = std::string("\xFF\xFE\x80") + "မြန်မာ";
        const auto cps = MyanmarShaper::decodeUtf8Safe(badUtf8);
        assert(!cps.empty());
        assert(cps[0] == 0xFFFDU);
        auto block = shaper.shapeText(badUtf8, noto, noto, 16.0f, 0.0f, 1.15f,
                                      {1, 1, 1, 1}, false, false);
        assert(block != nullptr);
        assert(!block->lines.empty());
    }

    // 6. Verify pure Unicode is NOT falsely flagged as Zawgyi, while Zawgyi string converts cleanly
    {
        assert(!MyanmarShaper::isLikelyZawgyi("မင်္ဂလာပါ မြန်မာဘာသာ"));
        // Zawgyi "မဂၤလာပါ" (using 0x1064 kinzi or 0x1031 leading vowel + 0x103B medial ra)
        const std::string zawgyiSample = MyanmarShaper::encodeUtf8({0x1019, 0x1002, 0x1064, 0x101C, 0x102C, 0x1015, 0x102B});
        assert(MyanmarShaper::isLikelyZawgyi(zawgyiSample));
        const std::string converted = MyanmarShaper::convertZawgyiToUnicode(zawgyiSample);
        assert(!converted.empty());
        assert(converted.find("\xE1\x80\x84\xE1\x80\xBA\xE1\x80\xB9") != std::string::npos); // contains U+1004 U+103A U+1039
    }

    std::cout << "shaping_test PASSED all Myanmar Unicode & HarfBuzz assertions.\n";
    return 0;
}
