#pragma once

#include "font/FontManager.hpp"
#include "mod/Config.hpp"
#include "text/MyanmarShaper.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace myanmar_unicode {

enum class RenderCategory : uint8_t {
    General = 0,
    ChatMessage,
    ChatInput,
    ChatPlayerName,
    ChatHistory,
    ItemName,
    ItemDescription,
    ItemTooltip,
    MainMenu,
    PlayScreen,
    WorldScreen,
    CreateWorld,
    EditWorld,
    Inventory,
    Crafting,
    GameSettings,
    Marketplace,
    DialogPopup,
    OtherGameUi,
};

struct UiRect {
    float x0{};
    float x1{};
    float y0{};
    float y1{};
};

struct UiColor {
    float r{1.0f};
    float g{1.0f};
    float b{1.0f};
    float a{1.0f};
};

struct UiTextMeasure {
    float fontSize{1.0f};
    float linePadding{0.0f};
    bool renderShadow{true};
    bool showColorSymbol{false};
    bool hideHyphen{false};
};

struct UiCaretMeasure {
    int position{-1};
    bool shouldRender{false};
};

struct BedrockTessellatorBindings {
    using TessellatorBeginFn = void (*)(void *tessellator, void *debugCallback, int primitiveMode, int vertexCount, int noIndices);
    using TessellatorColorFn = void (*)(void *tessellator, float r, float g, float b, float a);
    using TessellatorVertexFn = void (*)(void *tessellator, float x, float y, float z);
    using RenderMeshImmediatelyFn = void (*)(void *screenContext, void *tessellator, void *material, void *meshData);
    using FillRectangleFn = void (*)(void *renderContext, const UiRect &rect, const UiColor &color, float alpha);

    TessellatorBeginFn tessBegin{};
    TessellatorColorFn tessColor{};
    TessellatorVertexFn tessVertex{};
    RenderMeshImmediatelyFn renderMesh{};
    FillRectangleFn fillRectangle{};
    void *uiFillMaterialPtr{};
    bool tessellatorReady{};
};

class TextRenderer {
public:
    TextRenderer() = default;
    ~TextRenderer() = default;

    void configure(const ModConfig &config, FontManager *fontManager, MyanmarShaper *shaper);
    void setBindings(const BedrockTessellatorBindings &bindings);

    [[nodiscard]] bool isCategoryEnabled(RenderCategory category) const;
    [[nodiscard]] float measureWidth(std::string_view text,
                                     RenderCategory category,
                                     float mcFontSize,
                                     bool showColorSymbol) const;

    bool renderText(void *renderContext,
                    void *screenContext,
                    const UiRect &rect,
                    std::string_view text,
                    const UiColor &color,
                    float alpha,
                    HorizontalAlignment alignment,
                    const UiTextMeasure &measure,
                    const UiCaretMeasure &caret,
                    RenderCategory category);

    [[nodiscard]] std::uint64_t renderedTextCount() const noexcept {
        return mRenderedCount.load(std::memory_order_relaxed);
    }

    [[nodiscard]] bool usingTessellatorBatch() const noexcept {
        return mBindings.tessellatorReady && mConfig.preferTessellatorBatching;
    }

private:
    struct CategoryStyle {
        std::shared_ptr<LoadedFont> font;
        std::shared_ptr<LoadedFont> fallback;
        float categoryFontSize{16.0f};
        float lineSpacing{1.15f};
    };

    [[nodiscard]] CategoryStyle resolveCategoryStyle(RenderCategory category) const;

    ModConfig mConfig{};
    FontManager *mFontManager{};
    MyanmarShaper *mShaper{};
    BedrockTessellatorBindings mBindings{};
    std::atomic<std::uint64_t> mRenderedCount{0};
};

} // namespace myanmar_unicode
