#include "font/FontLoader.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>

#include FT_OUTLINE_H

namespace myanmar_unicode {

namespace {
std::string toLowerAscii(std::string s) {
    for (char &c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

uint8_t quantizeAlpha(uint8_t a) {
    // 8 alpha levels preserves smooth anti-aliasing while merging flat runs into spans
    if (a < 24) return 0;
    if (a >= 232) return 255;
    return static_cast<uint8_t>((static_cast<unsigned>(a) + 16U) & ~0x1FU);
}

std::vector<GlyphSpan> compressBitmapToSpans(const FT_Bitmap &bitmap, int offsetX, int offsetY) {
    std::vector<GlyphSpan> spans;
    if (bitmap.width == 0 || bitmap.rows == 0 || !bitmap.buffer) {
        return spans;
    }

    const int width = static_cast<int>(bitmap.width);
    const int height = static_cast<int>(bitmap.rows);
    const int pitch = bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch;

    spans.reserve(static_cast<std::size_t>(height) * 2U);

    for (int row = 0; row < height; ++row) {
        const uint8_t *rowPtr = bitmap.buffer + row * pitch;
        int col = 0;
        while (col < width) {
            uint8_t q = 0;
            if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                q = quantizeAlpha(rowPtr[col]);
            } else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                const uint8_t byte = rowPtr[col >> 3];
                const bool set = ((byte >> (7 - (col & 7))) & 1U) != 0;
                q = set ? 255 : 0;
            }
            if (q == 0) {
                ++col;
                continue;
            }
            int endCol = col + 1;
            while (endCol < width) {
                uint8_t nextQ = 0;
                if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                    nextQ = quantizeAlpha(rowPtr[endCol]);
                } else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                    const uint8_t byte = rowPtr[endCol >> 3];
                    const bool set = ((byte >> (7 - (endCol & 7))) & 1U) != 0;
                    nextQ = set ? 255 : 0;
                }
                if (nextQ != q) break;
                ++endCol;
            }
            spans.push_back(GlyphSpan{
                .x0 = static_cast<int16_t>(offsetX + col),
                .y0 = static_cast<int16_t>(offsetY + row),
                .x1 = static_cast<int16_t>(offsetX + endCol),
                .y1 = static_cast<int16_t>(offsetY + row + 1),
                .alpha = q,
            });
            col = endCol;
        }
    }

    // Merge vertically identical adjacent spans to further cut draw quad count
    if (spans.size() > 1) {
        std::vector<GlyphSpan> merged;
        merged.reserve(spans.size());
        std::vector<bool> consumed(spans.size(), false);
        for (std::size_t i = 0; i < spans.size(); ++i) {
            if (consumed[i]) continue;
            GlyphSpan cur = spans[i];
            for (std::size_t j = i + 1; j < spans.size(); ++j) {
                if (consumed[j]) continue;
                if (spans[j].y0 == cur.y1 && spans[j].x0 == cur.x0 &&
                    spans[j].x1 == cur.x1 && spans[j].alpha == cur.alpha) {
                    cur.y1 = spans[j].y1;
                    consumed[j] = true;
                } else if (spans[j].y0 > cur.y1) {
                    break;
                }
            }
            merged.push_back(cur);
        }
        return merged;
    }

    return spans;
}
} // namespace

LoadedFont::~LoadedFont() {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    mGlyphCache.clear();
    mFifoOrder.clear();
    if (mHbFont) {
        hb_font_destroy(mHbFont);
        mHbFont = nullptr;
    }
    if (mFtFace) {
        FT_Done_Face(mFtFace);
        mFtFace = nullptr;
    }
}

bool LoadedFont::hasGlyph(uint32_t codePoint) const {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    if (!mFtFace) return false;
    return FT_Get_Char_Index(mFtFace, codePoint) != 0;
}

float LoadedFont::ascender(float pixelSize) const {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    if (!mFtFace || mFtFace->units_per_EM == 0) return pixelSize * 0.8f;
    return static_cast<float>(mFtFace->ascender) * pixelSize / static_cast<float>(mFtFace->units_per_EM);
}

float LoadedFont::descender(float pixelSize) const {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    if (!mFtFace || mFtFace->units_per_EM == 0) return -pixelSize * 0.2f;
    return static_cast<float>(mFtFace->descender) * pixelSize / static_cast<float>(mFtFace->units_per_EM);
}

float LoadedFont::lineHeight(float pixelSize) const {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    if (!mFtFace || mFtFace->units_per_EM == 0) return pixelSize * 1.2f;
    const float h = static_cast<float>(mFtFace->height) * pixelSize / static_cast<float>(mFtFace->units_per_EM);
    return h > 0.0f ? h : pixelSize * 1.2f;
}

std::shared_ptr<const RasterizedGlyph> LoadedFont::rasterizeGlyph(uint32_t glyphId,
                                                                  float pixelSize,
                                                                  bool bold,
                                                                  std::size_t maxCacheEntries) {
    const float clampedSize = std::clamp(pixelSize, 6.0f, 96.0f);
    const uint32_t sizeTenths = static_cast<uint32_t>(std::lround(clampedSize * 10.0f));
    const GlyphCacheKey key{glyphId, sizeTenths, bold};

    std::lock_guard<std::mutex> lock(mFaceMutex);
    if (auto it = mGlyphCache.find(key); it != mGlyphCache.end()) {
        return it->second;
    }

    if (!mFtFace) {
        return nullptr;
    }

    const FT_UInt px = static_cast<FT_UInt>(std::max(1L, std::lround(clampedSize)));
    if (FT_Set_Pixel_Sizes(mFtFace, 0, px) != 0) {
        return nullptr;
    }

    if (FT_Load_Glyph(mFtFace, glyphId, FT_LOAD_DEFAULT) != 0) {
        return nullptr;
    }

    if (bold && mFtFace->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
        FT_Outline_Embolden(&mFtFace->glyph->outline, static_cast<FT_Pos>(clampedSize * 2.5f));
    }

    if (FT_Render_Glyph(mFtFace->glyph, FT_RENDER_MODE_NORMAL) != 0) {
        return nullptr;
    }

    auto out = std::make_shared<RasterizedGlyph>();
    out->glyphId = glyphId;
    out->pixelSize = clampedSize;
    out->bold = bold;
    out->width = static_cast<int>(mFtFace->glyph->bitmap.width);
    out->height = static_cast<int>(mFtFace->glyph->bitmap.rows);
    out->bearingX = mFtFace->glyph->bitmap_left;
    out->bearingY = mFtFace->glyph->bitmap_top;
    out->advanceX = static_cast<float>(mFtFace->glyph->advance.x) / 64.0f;
    out->spans = compressBitmapToSpans(mFtFace->glyph->bitmap,
                                       mFtFace->glyph->bitmap_left,
                                       -mFtFace->glyph->bitmap_top);

    const std::size_t limit = std::max<std::size_t>(64, maxCacheEntries);
    if (mGlyphCache.size() >= limit && !mFifoOrder.empty()) {
        const auto evict = mFifoOrder.front();
        mFifoOrder.erase(mFifoOrder.begin());
        mGlyphCache.erase(evict);
    }
    mFifoOrder.push_back(key);
    mGlyphCache.emplace(key, out);
    return out;
}

void LoadedFont::clearGlyphCache() {
    std::lock_guard<std::mutex> lock(mFaceMutex);
    mGlyphCache.clear();
    mFifoOrder.clear();
}

FontLoader::FontLoader() = default;

FontLoader::~FontLoader() {
    std::lock_guard<std::mutex> lock(mLibraryMutex);
    if (mLibrary) {
        FT_Done_FreeType(mLibrary);
        mLibrary = nullptr;
    }
}

bool FontLoader::init(std::string *outError) {
    std::lock_guard<std::mutex> lock(mLibraryMutex);
    if (mLibrary) return true;
    const FT_Error err = FT_Init_FreeType(&mLibrary);
    if (err != 0 || !mLibrary) {
        if (outError) {
            *outError = "FT_Init_FreeType failed with code " + std::to_string(err);
        }
        mLibrary = nullptr;
        return false;
    }
    return true;
}

bool FontLoader::validateFontFileHeader(const std::filesystem::path &path, std::string *outError) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        if (outError) *outError = "Font file does not exist or is not a regular file";
        return false;
    }

    const auto ext = toLowerAscii(path.extension().string());
    if (ext != ".ttf" && ext != ".otf") {
        if (outError) *outError = "Unsupported font extension (expected .ttf or .otf)";
        return false;
    }

    const auto fileSize = std::filesystem::file_size(path, ec);
    if (ec || fileSize < 64 || fileSize > 64ULL * 1024ULL * 1024ULL) {
        if (outError) *outError = "Invalid font file size";
        return false;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (outError) *outError = "Cannot open font file for reading";
        return false;
    }

    std::array<uint8_t, 4> magic{};
    in.read(reinterpret_cast<char *>(magic.data()), magic.size());
    if (!in || in.gcount() != 4) {
        if (outError) *outError = "Failed to read font header";
        return false;
    }

    const bool isSfnt = (magic[0] == 0x00 && magic[1] == 0x01 && magic[2] == 0x00 && magic[3] == 0x00);
    const bool isTrue = (std::memcmp(magic.data(), "true", 4) == 0);
    const bool isOtf = (std::memcmp(magic.data(), "OTTO", 4) == 0);
    const bool isTtc = (std::memcmp(magic.data(), "ttcf", 4) == 0);

    if (!isSfnt && !isTrue && !isOtf && !isTtc) {
        if (outError) *outError = "Invalid TTF/OTF sfnt magic header";
        return false;
    }

    return true;
}

std::shared_ptr<LoadedFont> FontLoader::loadFromFile(const std::filesystem::path &path,
                                                     const std::string &id,
                                                     bool isDefaultFallback,
                                                     std::string *outError) {
    std::string headerErr;
    if (!validateFontFileHeader(path, &headerErr)) {
        if (outError) *outError = headerErr;
        return nullptr;
    }

    std::lock_guard<std::mutex> libLock(mLibraryMutex);
    if (!mLibrary) {
        if (outError) *outError = "FontLoader is not initialized";
        return nullptr;
    }

    FT_Face face = nullptr;
    const FT_Error ftErr = FT_New_Face(mLibrary, path.string().c_str(), 0, &face);
    if (ftErr != 0 || !face) {
        if (outError) *outError = "FreeType failed to parse font (error " + std::to_string(ftErr) + ")";
        return nullptr;
    }

    if (FT_Select_Charmap(face, FT_ENCODING_UNICODE) != 0) {
        FT_Done_Face(face);
        if (outError) *outError = "Font lacks a Unicode charmap";
        return nullptr;
    }

    if (FT_Set_Pixel_Sizes(face, 0, 16) != 0) {
        FT_Done_Face(face);
        if (outError) *outError = "Font does not support scalable pixel sizing";
        return nullptr;
    }

    hb_font_t *hbFont = hb_ft_font_create_referenced(face);
    if (!hbFont) {
        FT_Done_Face(face);
        if (outError) *outError = "HarfBuzz failed to create font handle";
        return nullptr;
    }
    hb_ft_font_set_funcs(hbFont);

    auto loaded = std::make_shared<LoadedFont>();
    loaded->mFtFace = face;
    loaded->mHbFont = hbFont;
    loaded->mMeta.id = id;
    loaded->mMeta.fileName = path.filename().string();
    loaded->mMeta.familyName = face->family_name ? face->family_name : loaded->mMeta.fileName;
    loaded->mMeta.styleName = face->style_name ? face->style_name : "Regular";
    loaded->mMeta.filePath = path;
    loaded->mMeta.glyphCount = static_cast<uint32_t>(std::max<FT_Long>(0, face->num_glyphs));
    loaded->mMeta.isDefaultFallback = isDefaultFallback;

    const bool hasKa = FT_Get_Char_Index(face, 0x1000) != 0;
    const bool hasMa = FT_Get_Char_Index(face, 0x1019) != 0;
    const bool hasVirama = FT_Get_Char_Index(face, 0x1039) != 0;
    const bool hasAsat = FT_Get_Char_Index(face, 0x103A) != 0;
    loaded->mMeta.hasMyanmarGlyphs = hasKa && hasMa;
    loaded->mMeta.supportsKinziAndVirama = hasVirama && hasAsat;

    return loaded;
}

} // namespace myanmar_unicode
