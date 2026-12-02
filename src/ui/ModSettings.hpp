#pragma once

#include "font/FontManager.hpp"
#include "hooks/RenderHooks.hpp"
#include "mod/Config.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace myanmar_unicode {

class ModSettings {
public:
    using ConfigApplyCallback = std::function<void(const ModConfig &)>;
    using CacheClearCallback = std::function<void()>;

    ModSettings() = default;
    ~ModSettings() = default;

    void initialize(const std::string &modId,
                    ModConfig *config,
                    FontManager *fontManager,
                    ConfigApplyCallback onConfigChanged,
                    CacheClearCallback onClearCache);

    void registerMenus();
    void unregisterMenus();
    void refreshDynamicMenus();

    void setFontOverlayOpen(bool open);
    [[nodiscard]] bool isFontOverlayOpen() const noexcept {
        return mFontOverlayOpen.load(std::memory_order_acquire);
    }

    // Handles touch events when the in-game Font Manager overlay is open.
    bool handleTouchEvent(int action, float x, float y);
    void renderFontOverlay();

private:
    void registerFontsForPreview();
    std::string buildFontRadioList(const std::string &currentValue, bool allowDefaultInherit) const;
    void applySelectedFontForTarget(const std::string &target, const std::string &fontName);
    void triggerImportFromPath(const std::string &path);
    void triggerDeleteFont(const std::string &fontName);
    void rebuildOverlayLayoutAndDraw();

    struct TouchButton {
        float x{};
        float y{};
        float w{};
        float h{};
        std::function<void()> action;
    };

    std::string mModId;
    ModConfig *mConfig{};
    FontManager *mFontManager{};
    ConfigApplyCallback mOnConfigChanged;
    CacheClearCallback mOnClearCache;

    mutable std::mutex mMutex;
    std::atomic_bool mMenusRegistered{false};
    std::atomic_bool mFontOverlayOpen{false};

    std::vector<FontMetadata> mInstalledCache;
    std::vector<ExternalFontCandidate> mScannedCache;
    int mSelectedInstalledIdx{0};
    int mSelectedExternalIdx{0};
    std::string mStatusBanner{"Ready"};
    std::vector<TouchButton> mOverlayButtons;
};

} // namespace myanmar_unicode
