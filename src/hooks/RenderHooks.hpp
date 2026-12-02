#pragma once

#include "chat/ChatIntegration.hpp"
#include "render/TextRenderer.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace myanmar_unicode {

enum class CompatibilityState : uint8_t {
    Pending = 0,
    VerifiedTarget,      // 1.26.60 - 1.26.66 with all primary UI hooks resolved
    CompatibleFallback,  // Core VTable hooks resolved, optional signatures partial
    UnsupportedOrFailed, // Critical render hooks could not be resolved; safely disabled
};

struct HookStatusSnapshot {
    CompatibilityState state{CompatibilityState::Pending};
    std::string detectedMcVersion{"unknown"};
    bool drawTextHooked{};
    bool getLineLengthHooked{};
    bool fillRectResolved{};
    bool drawDebugTextHooked{};
    bool hoverBoxHooked{};
    bool chatHooksReady{};
    bool containerHooksReady{};
    bool optionEditorHooked{};
    bool guiDataHooked{};
    bool tessellatorReady{};
    std::string lastError;
};

class RenderHooks {
public:
    static RenderHooks &instance();

    void attachDependencies(TextRenderer *renderer, ChatIntegration *chat);
    void setEnabled(bool enabled);

    // Installs dlopen watcher or hooks libminecraftpe.so immediately if loaded.
    bool initialize();
    void shutdown();

    [[nodiscard]] HookStatusSnapshot status() const;
    [[nodiscard]] bool isVersionSupportedRange(std::string_view version) const;

private:
    RenderHooks() = default;
    ~RenderHooks() = default;

    bool tryInstallMinecraftHooks();
    void onMinecraftLibraryLoaded();

    static void *dlopenDetour(const char *filename, int flags);
    static void drawTextDetour(void *context, void *font, const UiRect &rect, std::string &&text,
                               const UiColor &color, uint8_t alignment, float alpha,
                               const UiTextMeasure &measure, const UiCaretMeasure &caret);
    static float getLineLengthDetour(void *context, void *font, const std::string &text,
                                     float fontSize, bool showColorSymbol);
    static void drawDebugTextDetour(void *context, const UiRect &rect, std::string &&text,
                                    const UiColor &color, float alpha, uint8_t alignment,
                                    const UiTextMeasure &measure, const UiCaretMeasure &caret);
    static void finishDetour(void *context);
    static void renderHoverBoxDetour(void *self, void *context, void *client, void *area, float value);
    static void *chatOpenDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h);
    static void *chatCloseDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h);
    static void *containerOpenDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h);
    static void *containerCloseDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h);
    static void controlOptionRenderDetour(void *self, void *ctx, void *a2, void *a3, void *a4, void *a5);
    static void guiDataAddMessageDetour(void *guiData, void *guiMessage, int32_t profanityContext);
    static std::string versionStringDetour(void *self);
    static void *clientUpdateDetour(void *clientInstance, bool arg);

    [[nodiscard]] RenderCategory classifyCurrentContext(std::string_view text) const;

    mutable std::mutex mMutex;
    TextRenderer *mRenderer{};
    ChatIntegration *mChat{};
    std::atomic_bool mEnabled{true};
    std::atomic_bool mHooksInstalled{false};
    std::atomic<void *> mClientInstance{nullptr};
    HookStatusSnapshot mStatus{};
};

} // namespace myanmar_unicode
