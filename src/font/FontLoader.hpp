#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>

namespace myanmar_unicode {

struct GlyphSpan {
    int16_t x0{};
    int16_t y0{};
    int16_t x1{};
    int16_t y1{};
    uint8_t alpha{};
};

struct RasterizedGlyph {
    uint32_t glyphId{};
    float pixelSize{};
    bool bold{};
    int width{};
    int height{};
    int bearingX{};
    int bearingY{};
    float advanceX{};
    std::vector<GlyphSpan> spans;
};

struct FontMetadata {
    std::string id;
    std::string fileName;
    std::string familyName;
    std::string styleName;
    std::filesystem::path filePath;
    uint32_t glyphCount{};
    bool isDefaultFallback{};
    bool hasMyanmarGlyphs{};
    bool supportsKinziAndVirama{};
    std::string error;
};

class LoadedFont {
public:
    LoadedFont() = default;
    ~LoadedFont();

    LoadedFont(const LoadedFont &) = delete;
    LoadedFont &operator=(const LoadedFont &) = delete;

    [[nodiscard]] const FontMetadata &metadata() const noexcept { return mMeta; }
    [[nodiscard]] FT_Face ftFace() const noexcept { return mFtFace; }
    [[nodiscard]] hb_font_t *hbFont() const noexcept { return mHbFont; }
    [[nodiscard]] bool isValid() const noexcept { return mFtFace != nullptr && mHbFont != nullptr; }

    [[nodiscard]] bool hasGlyph(uint32_t codePoint) const;
    [[nodiscard]] float ascender(float pixelSize) const;
    [[nodiscard]] float descender(float pixelSize) const;
    [[nodiscard]] float lineHeight(float pixelSize) const;

    // Thread-safe glyph rasterization using this font's mutex.
    std::shared_ptr<const RasterizedGlyph> rasterizeGlyph(uint32_t glyphId, float pixelSize, bool bold,
                                                          std::size_t maxCacheEntries);
    void clearGlyphCache();

private:
    friend class FontLoader;

    struct GlyphCacheKey {
        uint32_t glyphId{};
        uint32_t sizeTenths{};
        bool bold{};
        bool operator==(const GlyphCacheKey &other) const noexcept {
            return glyphId == other.glyphId && sizeTenths == other.sizeTenths && bold == other.bold;
        }
    };

    struct GlyphCacheHash {
        std::size_t operator()(const GlyphCacheKey &k) const noexcept {
            std::size_t h = std::hash<uint32_t>{}(k.glyphId);
            h ^= std::hash<uint32_t>{}(k.sizeTenths) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<bool>{}(k.bold) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return h;
        }
    };

    FontMetadata mMeta;
    FT_Face mFtFace{};
    hb_font_t *mHbFont{};
    mutable std::mutex mFaceMutex;
    std::unordered_map<GlyphCacheKey, std::shared_ptr<const RasterizedGlyph>, GlyphCacheHash> mGlyphCache;
    std::vector<GlyphCacheKey> mFifoOrder;
};

class FontLoader {
public:
    FontLoader();
    ~FontLoader();

    FontLoader(const FontLoader &) = delete;
    FontLoader &operator=(const FontLoader &) = delete;

    [[nodiscard]] bool init(std::string *outError = nullptr);
    [[nodiscard]] bool isInitialized() const noexcept { return mLibrary != nullptr; }

    static bool validateFontFileHeader(const std::filesystem::path &path, std::string *outError = nullptr);

    std::shared_ptr<LoadedFont> loadFromFile(const std::filesystem::path &path,
                                             const std::string &id,
                                             bool isDefaultFallback,
                                             std::string *outError = nullptr);

private:
    FT_Library mLibrary{};
    std::mutex mLibraryMutex;
};

} // namespace myanmar_unicode
