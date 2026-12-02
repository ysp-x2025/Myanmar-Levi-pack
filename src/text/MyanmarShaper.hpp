#pragma once

#include "font/FontLoader.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace myanmar_unicode {

struct RgbaColor {
    float r{1.0f};
    float g{1.0f};
    float b{1.0f};
    float a{1.0f};
};

enum class HorizontalAlignment : uint8_t {
    Left = 0,
    Right = 1,
    Center = 2,
};

struct ShapedGlyph {
    uint32_t glyphId{};
    uint32_t cluster{};
    float xAdvance{};
    float yAdvance{};
    float xOffset{};
    float yOffset{};
    RgbaColor color{};
    bool bold{};
    bool italic{};
    std::shared_ptr<LoadedFont> font;
};

struct ShapedLine {
    std::vector<ShapedGlyph> glyphs;
    float width{};
    float ascender{};
    float descender{};
};

struct ShapedTextBlock {
    std::vector<ShapedLine> lines;
    float maxWidth{};
    float totalHeight{};
    float lineHeight{};
    bool usedFallbackFont{};
};

struct FormatSegment {
    std::string text;
    RgbaColor color{};
    bool hasExplicitColor{};
    bool bold{};
    bool italic{};
};

class MyanmarShaper {
public:
    MyanmarShaper() = default;
    ~MyanmarShaper() = default;

    // Fast UTF-8 scan to check if any Myanmar or Zawgyi code point is present.
    static bool containsMyanmarOrExtended(std::string_view utf8);
    static bool isMyanmarCodePoint(uint32_t cp) noexcept;
    static bool isMyanmarCombiningOrDependent(uint32_t cp) noexcept;

    // Decodes UTF-8 safely, replacing malformed byte sequences with U+FFFD.
    static std::vector<uint32_t> decodeUtf8Safe(std::string_view utf8);
    static std::string encodeUtf8(const std::vector<uint32_t> &codePoints);

    // Optional Zawgyi detection and Unicode conversion.
    static bool isLikelyZawgyi(std::string_view utf8);
    static std::string convertZawgyiToUnicode(std::string_view utf8);

    // Parses Minecraft § color/style codes without mutating non-formatting Myanmar text.
    static std::vector<FormatSegment> parseMinecraftFormatting(std::string_view utf8,
                                                               const RgbaColor &baseColor,
                                                               bool stripColorSymbols = true);

    // Measures single-line shaped width at pixelSize.
    float measureLineWidth(std::string_view utf8,
                           const std::shared_ptr<LoadedFont> &primaryFont,
                           const std::shared_ptr<LoadedFont> &fallbackFont,
                           float pixelSize,
                           bool zawgyiAutoConvert,
                           bool showColorSymbol = false);

    // Shapes and optionally wraps text into positioned glyphs.
    std::shared_ptr<const ShapedTextBlock> shapeText(std::string_view utf8,
                                                     const std::shared_ptr<LoadedFont> &primaryFont,
                                                     const std::shared_ptr<LoadedFont> &fallbackFont,
                                                     float pixelSize,
                                                     float maxLineWidth,
                                                     float lineSpacingMultiplier,
                                                     const RgbaColor &baseColor,
                                                     bool zawgyiAutoConvert,
                                                     bool showColorSymbol = false,
                                                     std::size_t maxCacheEntries = 512);

    void clearCache();

private:
    struct ShapeRun {
        std::vector<uint32_t> codePoints;
        bool isMyanmar{};
        RgbaColor color{};
        bool bold{};
        bool italic{};
    };

    struct CacheKey {
        std::string text;
        std::string primaryFontId;
        std::string fallbackFontId;
        uint32_t sizeTenths{};
        uint32_t maxWidthTenths{};
        uint32_t lineSpacingTenths{};
        uint32_t packedColor{};
        bool zawgyiAutoConvert{};
        bool showColorSymbol{};

        bool operator==(const CacheKey &o) const noexcept {
            return sizeTenths == o.sizeTenths && maxWidthTenths == o.maxWidthTenths &&
                   lineSpacingTenths == o.lineSpacingTenths && packedColor == o.packedColor &&
                   zawgyiAutoConvert == o.zawgyiAutoConvert && showColorSymbol == o.showColorSymbol &&
                   primaryFontId == o.primaryFontId && fallbackFontId == o.fallbackFontId &&
                   text == o.text;
        }
    };

    struct CacheKeyHash {
        std::size_t operator()(const CacheKey &k) const noexcept {
            std::size_t h = std::hash<std::string>{}(k.text);
            h ^= std::hash<std::string>{}(k.primaryFontId) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<uint32_t>{}(k.sizeTenths) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<uint32_t>{}(k.maxWidthTenths) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<uint32_t>{}(k.packedColor) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return h;
        }
    };

    static void shapeSingleRun(const ShapeRun &run,
                               const std::shared_ptr<LoadedFont> &primaryFont,
                               const std::shared_ptr<LoadedFont> &fallbackFont,
                               float pixelSize,
                               std::vector<ShapedGlyph> &outGlyphs,
                               float &outWidth,
                               bool &outUsedFallback);

    mutable std::mutex mCacheMutex;
    std::unordered_map<CacheKey, std::shared_ptr<const ShapedTextBlock>, CacheKeyHash> mCache;
    std::vector<CacheKey> mFifoOrder;
};

} // namespace myanmar_unicode
