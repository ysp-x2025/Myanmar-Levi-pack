#include "render/TextRenderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace myanmar_unicode {

namespace {
// Verified offsets for Minecraft Bedrock 1.26.6X from QYCottage/BedrockTools Render.hpp / UI.hpp
constexpr std::size_t kOffsetScreenContextColorHolder = 0x30;
constexpr std::size_t kOffsetScreenContextTessellator = 0xB0;
constexpr std::size_t kOffsetShaderColorDirty = 0x10;
constexpr std::size_t kRenderMeshDataSize = 0x58;
constexpr int kPrimitiveQuadList = 2; // PrimitiveMode::QuadList in Bedrock

class ScopedMcShaderColor {
public:
    explicit ScopedMcShaderColor(void *screenContext) {
        if (!screenContext) return;
        mHolder = *reinterpret_cast<std::byte **>(
            static_cast<std::byte *>(screenContext) + kOffsetScreenContextColorHolder);
        if (!mHolder) return;
        std::memcpy(mSaved.data(), mHolder, sizeof(mSaved));
        const std::array<float, 4> white{1.0f, 1.0f, 1.0f, 1.0f};
        std::memcpy(mHolder, white.data(), sizeof(white));
        mHolder[kOffsetShaderColorDirty] = std::byte{1};
    }

    ~ScopedMcShaderColor() {
        if (!mHolder) return;
        std::memcpy(mHolder, mSaved.data(), sizeof(mSaved));
        mHolder[kOffsetShaderColorDirty] = std::byte{1};
    }

    explicit operator bool() const noexcept { return mHolder != nullptr; }

private:
    std::byte *mHolder{};
    std::array<std::byte, 16> mSaved{};
};

struct DrawQuad {
    float x0;
    float y0;
    float x1;
    float y1;
    UiColor color;
};

} // namespace

void TextRenderer::configure(const ModConfig &config, FontManager *fontManager, MyanmarShaper *shaper) {
    mConfig = config;
    mFontManager = fontManager;
    mShaper = shaper;
}

void TextRenderer::setBindings(const BedrockTessellatorBindings &bindings) {
    mBindings = bindings;
}

bool TextRenderer::isCategoryEnabled(RenderCategory category) const {
    if (!mConfig.enabled || !mConfig.enableTextRendering) return false;

    switch (category) {
        case RenderCategory::General:
            return true;
        case RenderCategory::ChatMessage:
            return mConfig.enableChatRendering && mConfig.enableChatMessages;
        case RenderCategory::ChatInput:
            return mConfig.enableChatRendering && mConfig.enableChatInput;
        case RenderCategory::ChatPlayerName:
            return mConfig.enableChatRendering && mConfig.enableChatPlayerNames;
        case RenderCategory::ChatHistory:
            return mConfig.enableChatRendering && mConfig.enableChatHistory;
        case RenderCategory::ItemName:
            return mConfig.enableItemRendering && mConfig.enableItemNames;
        case RenderCategory::ItemDescription:
            return mConfig.enableItemRendering && mConfig.enableItemDescriptions;
        case RenderCategory::ItemTooltip:
            return mConfig.enableItemRendering && mConfig.enableItemTooltips;
        case RenderCategory::MainMenu:
            return mConfig.enableOtherScreensRendering && mConfig.enableMainMenuText;
        case RenderCategory::PlayScreen:
            return mConfig.enableOtherScreensRendering && mConfig.enablePlayScreenText;
        case RenderCategory::WorldScreen:
            return mConfig.enableOtherScreensRendering && mConfig.enableWorldScreenText;
        case RenderCategory::CreateWorld:
            return mConfig.enableOtherScreensRendering && mConfig.enableCreateWorldText;
        case RenderCategory::EditWorld:
            return mConfig.enableOtherScreensRendering && mConfig.enableEditWorldText;
        case RenderCategory::Inventory:
            return mConfig.enableOtherScreensRendering && mConfig.enableInventoryText;
        case RenderCategory::Crafting:
            return mConfig.enableOtherScreensRendering && mConfig.enableCraftingText;
        case RenderCategory::GameSettings:
            return mConfig.enableOtherScreensRendering && mConfig.enableGameSettingsText;
        case RenderCategory::Marketplace:
            return mConfig.enableOtherScreensRendering && mConfig.enableMarketplaceText;
        case RenderCategory::DialogPopup:
            return mConfig.enableOtherScreensRendering && mConfig.enableDialogPopupText;
        case RenderCategory::OtherGameUi:
            return mConfig.enableOtherScreensRendering && mConfig.enableOtherGameUiText;
    }
    return true;
}

TextRenderer::CategoryStyle TextRenderer::resolveCategoryStyle(RenderCategory category) const {
    CategoryStyle style;
    if (!mFontManager) return style;

    style.fallback = mFontManager->defaultFallbackFont();
    std::string fontName = mConfig.defaultFont;
    style.categoryFontSize = mConfig.fontSize;
    style.lineSpacing = mConfig.lineSpacing;

    switch (category) {
        case RenderCategory::ChatMessage:
        case RenderCategory::ChatInput:
        case RenderCategory::ChatPlayerName:
        case RenderCategory::ChatHistory:
            if (!mConfig.chatFont.empty()) fontName = mConfig.chatFont;
            style.categoryFontSize = mConfig.chatFontSize;
            style.lineSpacing = mConfig.chatLineSpacing;
            break;
        case RenderCategory::ItemName:
        case RenderCategory::ItemDescription:
        case RenderCategory::ItemTooltip:
            if (!mConfig.itemFont.empty()) fontName = mConfig.itemFont;
            style.categoryFontSize = mConfig.itemFontSize;
            break;
        case RenderCategory::MainMenu:
        case RenderCategory::PlayScreen:
        case RenderCategory::WorldScreen:
        case RenderCategory::CreateWorld:
        case RenderCategory::EditWorld:
        case RenderCategory::Inventory:
        case RenderCategory::Crafting:
        case RenderCategory::GameSettings:
        case RenderCategory::Marketplace:
        case RenderCategory::DialogPopup:
        case RenderCategory::OtherGameUi:
            if (!mConfig.otherScreenFont.empty()) fontName = mConfig.otherScreenFont;
            style.categoryFontSize = mConfig.otherScreenFontSize;
            break;
        case RenderCategory::General:
            break;
    }

    style.font = mFontManager->getFontOrDefault(fontName);
    return style;
}

float TextRenderer::measureWidth(std::string_view text,
                                 RenderCategory category,
                                 float mcFontSize,
                                 bool showColorSymbol) const {
    if (!mShaper || !mFontManager || text.empty()) return 0.0f;
    const auto style = resolveCategoryStyle(category);
    if (!style.font) return 0.0f;

    const float effectiveScale = std::max(0.25f, mcFontSize) * mConfig.textScale * (style.categoryFontSize / 16.0f);
    const float uiTargetEm = 10.0f * effectiveScale;
    const float rasterPx = std::clamp(uiTargetEm * 2.0f, 16.0f, 64.0f);
    const float uiPerPx = uiTargetEm / rasterPx;

    const float shapedWidthPx = mShaper->measureLineWidth(
        text, style.font, style.fallback, rasterPx, mConfig.zawgyiAutoConvert, showColorSymbol);
    return shapedWidthPx * uiPerPx;
}

bool TextRenderer::renderText(void *renderContext,
                              void *screenContext,
                              const UiRect &rect,
                              std::string_view text,
                              const UiColor &color,
                              float alpha,
                              HorizontalAlignment alignment,
                              const UiTextMeasure &measure,
                              const UiCaretMeasure &caret,
                              RenderCategory category) {
    if (!renderContext || !mShaper || !mFontManager || text.empty()) {
        return false;
    }
    if (!isCategoryEnabled(category)) {
        return false;
    }

    const auto style = resolveCategoryStyle(category);
    if (!style.font || !style.font->isValid()) {
        return false;
    }

    const float effectiveAlpha = std::clamp(color.a * alpha, 0.0f, 1.0f);
    if (effectiveAlpha <= 0.005f) {
        return true;
    }

    const float effectiveScale =
        std::max(0.25f, measure.fontSize) * mConfig.textScale * (style.categoryFontSize / 16.0f);
    const float uiTargetEm = 10.0f * effectiveScale;
    const float rasterPx = std::clamp(uiTargetEm * 2.0f, 16.0f, 64.0f);
    const float uiPerPx = uiTargetEm / rasterPx;

    const float boxWidthUi = rect.x1 - rect.x0;
    const float maxWidthPx = (boxWidthUi > 2.0f) ? (boxWidthUi / uiPerPx) : 0.0f;

    const auto block = mShaper->shapeText(
        text,
        style.font,
        style.fallback,
        rasterPx,
        maxWidthPx,
        style.lineSpacing,
        RgbaColor{color.r, color.g, color.b, effectiveAlpha},
        mConfig.zawgyiAutoConvert,
        measure.showColorSymbol,
        static_cast<std::size_t>(std::clamp(mConfig.glyphCacheCapacity / 2, 128, 2048)));

    if (!block || block->lines.empty()) {
        return false;
    }

    const bool drawShadow = mConfig.renderShadow && measure.renderShadow;
    const float shadowShiftUi = 0.65f * effectiveScale;
    const float lineAdvanceUi = (block->lineHeight * uiPerPx) + measure.linePadding;

    std::vector<DrawQuad> quads;
    quads.reserve(text.size() * 20U);

    float lineTopY = rect.y0 + mConfig.verticalOffset;
    const float rectHeight = rect.y1 - rect.y0;
    if (rectHeight > lineAdvanceUi && block->lines.size() == 1) {
        // Vertically center single-line button/label text within rect bounds
        const float spare = rectHeight - uiTargetEm;
        if (spare > 0.5f && spare < uiTargetEm * 2.5f) {
            lineTopY = rect.y0 + spare * 0.5f + mConfig.verticalOffset;
        }
    }

    const std::size_t maxCachePerFont = static_cast<std::size_t>(std::max(256, mConfig.glyphCacheCapacity));

    for (std::size_t lineIdx = 0; lineIdx < block->lines.size(); ++lineIdx) {
        const auto &line = block->lines[lineIdx];
        const float lineWidthUi = line.width * uiPerPx;

        float startX = rect.x0 + mConfig.horizontalOffset;
        if (boxWidthUi > 0.5f) {
            if (alignment == HorizontalAlignment::Center) {
                startX = rect.x0 + (boxWidthUi - lineWidthUi) * 0.5f + mConfig.horizontalOffset;
            } else if (alignment == HorizontalAlignment::Right) {
                startX = rect.x1 - lineWidthUi + mConfig.horizontalOffset;
            }
        }

        const float baselineY = lineTopY + std::max(0.0f, line.ascender * uiPerPx);
        float penX = startX;

        for (const auto &g : line.glyphs) {
            const auto glyphFont = g.font ? g.font : style.font;
            const auto raster = glyphFont->rasterizeGlyph(g.glyphId, rasterPx, g.bold, maxCachePerFont);
            if (raster && !raster->spans.empty()) {
                const float gx = penX + g.xOffset * uiPerPx;
                const float gy = baselineY - g.yOffset * uiPerPx;
                const float slant = g.italic ? (0.18f * uiTargetEm) : 0.0f;

                if (drawShadow) {
                    const UiColor shadowColor{
                        g.color.r * 0.24f,
                        g.color.g * 0.24f,
                        g.color.b * 0.24f,
                        0.0f, // filled per span below
                    };
                    for (const auto &span : raster->spans) {
                        const float a = effectiveAlpha * (static_cast<float>(span.alpha) / 255.0f) * 0.85f;
                        if (a <= 0.02f) continue;
                        quads.push_back(DrawQuad{
                            .x0 = gx + static_cast<float>(span.x0) * uiPerPx + shadowShiftUi + slant * 0.3f,
                            .y0 = gy + static_cast<float>(span.y0) * uiPerPx + shadowShiftUi,
                            .x1 = gx + static_cast<float>(span.x1) * uiPerPx + shadowShiftUi + slant * 0.3f,
                            .y1 = gy + static_cast<float>(span.y1) * uiPerPx + shadowShiftUi,
                            .color = {shadowColor.r, shadowColor.g, shadowColor.b, a},
                        });
                    }
                }

                for (const auto &span : raster->spans) {
                    const float a = effectiveAlpha * (static_cast<float>(span.alpha) / 255.0f);
                    if (a <= 0.02f) continue;
                    quads.push_back(DrawQuad{
                        .x0 = gx + static_cast<float>(span.x0) * uiPerPx + slant * 0.3f,
                        .y0 = gy + static_cast<float>(span.y0) * uiPerPx,
                        .x1 = gx + static_cast<float>(span.x1) * uiPerPx + slant * 0.3f,
                        .y1 = gy + static_cast<float>(span.y1) * uiPerPx,
                        .color = {g.color.r, g.color.g, g.color.b, a},
                    });
                }
            }
            penX += g.xAdvance * uiPerPx;
        }

        // Draw active text-input caret on the last rendered line if requested
        if (caret.shouldRender && lineIdx + 1 == block->lines.size()) {
            float caretX = startX;
            if (caret.position > 0) {
                float acc = startX;
                for (const auto &g : line.glyphs) {
                    if (static_cast<int>(g.cluster) >= caret.position) break;
                    acc += g.xAdvance * uiPerPx;
                }
                caretX = acc;
            }
            quads.push_back(DrawQuad{
                .x0 = caretX,
                .y0 = lineTopY,
                .x1 = caretX + std::max(0.8f, 0.8f * effectiveScale),
                .y1 = lineTopY + uiTargetEm,
                .color = {color.r, color.g, color.b, effectiveAlpha},
            });
        }

        lineTopY += lineAdvanceUi;
    }

    if (quads.empty()) {
        mRenderedCount.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    // Primary Fast Path: Batch all glyph spans in a single Minecraft Tessellator QuadList mesh
    if (mConfig.preferTessellatorBatching && mBindings.tessellatorReady && screenContext &&
        mBindings.uiFillMaterialPtr) {
        void *tessellator = *reinterpret_cast<void **>(
            static_cast<std::byte *>(screenContext) + kOffsetScreenContextTessellator);
        if (tessellator) {
            ScopedMcShaderColor shaderColor(screenContext);
            if (shaderColor) {
                const int vertexCount = static_cast<int>(quads.size() * 4U);
                mBindings.tessBegin(tessellator, nullptr, kPrimitiveQuadList, vertexCount, 0);
                for (const auto &q : quads) {
                    mBindings.tessColor(tessellator, q.color.r, q.color.g, q.color.b, q.color.a);
                    mBindings.tessVertex(tessellator, q.x0, q.y0, 0.0f);
                    mBindings.tessVertex(tessellator, q.x0, q.y1, 0.0f);
                    mBindings.tessVertex(tessellator, q.x1, q.y1, 0.0f);
                    mBindings.tessVertex(tessellator, q.x1, q.y0, 0.0f);
                }
                std::array<std::byte, kRenderMeshDataSize> renderData{};
                mBindings.renderMesh(screenContext, tessellator, mBindings.uiFillMaterialPtr, renderData.data());
                mRenderedCount.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }
    }

    // Verified Fallback Path: MinecraftUIRenderContext::fillRectangle (VTable slot 17)
    if (mBindings.fillRectangle) {
        for (const auto &q : quads) {
            mBindings.fillRectangle(renderContext, UiRect{q.x0, q.x1, q.y0, q.y1}, q.color, q.color.a);
        }
        mRenderedCount.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    return false;
}

} // namespace myanmar_unicode
