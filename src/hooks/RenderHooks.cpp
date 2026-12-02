#include "hooks/RenderHooks.hpp"
#include "text/MyanmarShaper.hpp"

#include <array>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <dlfcn.h>
#include <vector>

#include <pl/Logger.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>
#include <pl/memory/Vtable.hpp>

namespace myanmar_unicode {

namespace {

constexpr std::string_view kMinecraftLib = "libminecraftpe.so";

// Verified VTable indices from QYCottage/BedrockTools (Minecraft Bedrock 1.26.6X)
constexpr std::size_t kVtGetLineLength = 2;
constexpr std::size_t kVtDrawText = 6;
constexpr std::size_t kVtFillRectangle = 17;
constexpr std::size_t kVtFinish = 31;
constexpr std::size_t kVtRenderHoverBox = 17;
constexpr std::size_t kVtRenderMaterialGroupGetMaterial = 2;
constexpr std::size_t kVtClientInstanceGetLocalPlayer = 31;

// Verified offsets from QYCottage/BedrockTools UI.hpp / Render.hpp
constexpr std::size_t kOffsetRenderContextScreenContext = 0x10;
constexpr std::size_t kOffsetGuiMessageBody = 0x8;
constexpr std::size_t kOffsetGuiMessageFullString = 0x70;
constexpr std::size_t kOffsetRenderMaterialGroup = 32;

// Verified ARM64 byte signatures from QYCottage/BedrockTools Signatures.cpp (1.26.6X)
constexpr std::string_view kSigVersionString =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 53 D0 3B D5 F3 03 08 AA ? ? ? F9 ? ? ? B4";
constexpr std::string_view kSigDrawText =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? A9 ? ? ? BC";
constexpr std::string_view kSigDrawDebugText =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? A9 ? ? ? BD";
constexpr std::string_view kSigClientInstanceUpdate =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 58 D0 3B D5 F3 03 00 AA";
constexpr std::string_view kSigContainerOpen =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 F4 03 00 AA ? ? ? 91";
constexpr std::string_view kSigContainerDtor =
    "? ? ? A9 ? ? ? F9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? 91 ? ? ? ? ? ? ? ? ? ? ? 91";
constexpr std::string_view kSigChatOpen =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F4 03 00 AA";
constexpr std::string_view kSigChatDtor =
    "? ? ? A9 ? ? ? F9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? F9 ? ? ? B4 ? ? ? A9";
constexpr std::string_view kSigControlOptionEditorRender =
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 55 D0 3B D5";
constexpr std::string_view kSigGuiDataAddMessage =
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? A9 F4 03 02 2A F3 03 00 AA 1F 01 09 EB";
constexpr std::string_view kSigTessellatorBegin =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 ? ? ? F9 ? ? ? B4 ? ? ? 39";
constexpr std::string_view kSigTessellatorColor =
    "? ? ? F9 ? ? ? B4 ? ? ? 39 ? ? ? 34 ? ? ? ? ? ? ? BD";
constexpr std::string_view kSigTessellatorVertex =
    "? ? ? F9 ? ? ? B4 ? ? ? A9 ? ? ? F9 ? ? ? B9 ? ? ? 39";
constexpr std::string_view kSigRenderMeshImmediately =
    "? ? ? D1 ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 F3 03 00 AA F4 03 01 AA";
constexpr std::string_view kSigRenderMaterialGroupCommon =
    "? ? ? 90 ? ? ? 91 ? ? ? F9 C0 03 5F D6";

// Minimal ABI-compatible Bedrock HashedString and MaterialPtr (for ui_fill_color lookup)
class McHashedString {
public:
    uint64_t hash{};
    std::string value;
    mutable const McHashedString *lastMatch{};

    explicit McHashedString(const char *text)
        : hash(computeHash(text ? std::string_view(text) : std::string_view{})),
          value(text ? text : ""),
          lastMatch(nullptr) {}

private:
    static uint64_t computeHash(std::string_view text) {
        if (text.empty()) return 0;
        constexpr uint64_t kOffset = 0xCBF29CE484222325ULL;
        constexpr uint64_t kPrime = 0x100000001B3ULL;
        uint64_t result = kOffset;
        for (char ch : text) {
            result = static_cast<uint64_t>(static_cast<unsigned char>(ch)) ^ (kPrime * result);
        }
        return result;
    }
};

struct McMaterialPtr {
    std::array<std::byte, 16> storage{};
    explicit operator bool() const noexcept {
        for (auto b : storage) {
            if (b != std::byte{0}) return true;
        }
        return false;
    }
};

// Function pointer typedefs matching ARM64 AAPCS64 Bedrock ABI
using DlopenFn = void *(*)(const char *, int);
using DrawTextFn = void (*)(void *, void *, const UiRect &, std::string &&, const UiColor &,
                            uint8_t, float, const UiTextMeasure &, const UiCaretMeasure &);
using GetLineLengthFn = float (*)(void *, void *, const std::string &, float, bool);
using DrawDebugTextFn = void (*)(void *, const UiRect &, std::string &&, const UiColor &,
                                 float, uint8_t, const UiTextMeasure &, const UiCaretMeasure &);
using FinishFn = void (*)(void *);
using RenderHoverBoxFn = void (*)(void *, void *, void *, void *, float);
using ScreenFn = void *(*)(void *, void *, void *, void *, void *, void *, void *, void *);
using ControlOptionRenderFn = void (*)(void *, void *, void *, void *, void *, void *);
using GuiDataAddMessageFn = void (*)(void *, void *, int32_t);
using VersionStringFn = std::string (*)(void *);
using ClientUpdateFn = void *(*)(void *, bool);

DlopenFn gDlopenOriginal = nullptr;
DrawTextFn gDrawTextOriginal = nullptr;
GetLineLengthFn gGetLineLengthOriginal = nullptr;
DrawDebugTextFn gDrawDebugTextOriginal = nullptr;
FinishFn gFinishOriginal = nullptr;
RenderHoverBoxFn gRenderHoverBoxOriginal = nullptr;
ScreenFn gChatOpenOriginal = nullptr;
ScreenFn gChatCloseOriginal = nullptr;
ScreenFn gContainerOpenOriginal = nullptr;
ScreenFn gContainerCloseOriginal = nullptr;
ControlOptionRenderFn gOptionRenderOriginal = nullptr;
GuiDataAddMessageFn gGuiDataAddMessageOriginal = nullptr;
VersionStringFn gVersionOriginal = nullptr;
ClientUpdateFn gClientUpdateOriginal = nullptr;

std::vector<pl::memory::HookHandle> gHookHandles;
pl::memory::HookHandle gDlopenHookHandle;
McMaterialPtr gUiFillMaterial{};

std::atomic_int gContainerDepth{0};
thread_local int gHoverTooltipDepth = 0;
thread_local int gOptionEditorDepth = 0;
thread_local bool gInsideShapedRender = false;
thread_local bool gResolvingInDlopen = false;

pl::log::Logger &logRef() {
    return pl::log::Logger::getOrCreate("MyanmarUnicodeHooks");
}

bool installTrackedHook(uintptr_t target, void *detour, void **original, const char *label) {
    if (!target) {
        logRef().warn("Hook target unresolved: {}", label);
        return false;
    }
    pl::memory::HookHandle handle(reinterpret_cast<pl::memory::FuncPtr>(target),
                                  reinterpret_cast<pl::memory::FuncPtr>(detour),
                                  reinterpret_cast<pl::memory::FuncPtr *>(original));
    if (!handle.installed()) {
        logRef().warn("Failed to install hook: {}", label);
        return false;
    }
    gHookHandles.push_back(std::move(handle));
    return true;
}

uintptr_t resolveAdrpAddress(uintptr_t funcAddr) {
    // Resolves first ADRP+ADD / ADR pair in RenderMaterialGroup::common()
    const auto *insns = reinterpret_cast<const uint32_t *>(funcAddr);
    for (std::size_t i = 0; i < 8; ++i) {
        const uint32_t insn = insns[i];
        const uint32_t reg = insn & 0x1FU;
        if ((insn & 0x9F000000U) == 0x90000000U) {
            const uint64_t immLo = (insn >> 29) & 0x3U;
            const uint64_t immHi = (insn >> 5) & 0x7FFFFU;
            int64_t imm = static_cast<int64_t>((immHi << 2) | immLo);
            imm = (imm << 43) >> 31; // sign-extend 21-bit << 12
            const uintptr_t page = (reinterpret_cast<uintptr_t>(&insns[i]) & ~0xFFFULL) + imm;
            if (i + 1 < 8) {
                const uint32_t next = insns[i + 1];
                if ((next & 0xFF000000U) == 0x91000000U && ((next >> 5) & 0x1FU) == reg) {
                    uint32_t addImm = (next >> 10) & 0xFFFU;
                    if (next & 0x400000U) addImm <<= 12U;
                    return page + addImm;
                }
            }
            return page;
        }
    }
    return 0;
}

bool isPlayerInWorld(void *clientInstance) {
    if (!clientInstance) return false;
    auto **vtable = *reinterpret_cast<void ***>(clientInstance);
    if (!vtable || !vtable[kVtClientInstanceGetLocalPlayer]) return false;
    using GetLocalPlayerFn = void *(*)(void *);
    return reinterpret_cast<GetLocalPlayerFn>(vtable[kVtClientInstanceGetLocalPlayer])(clientInstance) != nullptr;
}

} // namespace

RenderHooks &RenderHooks::instance() {
    static RenderHooks inst;
    return inst;
}

void RenderHooks::attachDependencies(TextRenderer *renderer, ChatIntegration *chat) {
    std::lock_guard<std::mutex> lock(mMutex);
    mRenderer = renderer;
    mChat = chat;
}

void RenderHooks::setEnabled(bool enabled) {
    mEnabled.store(enabled, std::memory_order_release);
}

bool RenderHooks::isVersionSupportedRange(std::string_view version) const {
    // Verified range: 1.26.60 through 1.26.66
    static constexpr std::array<std::string_view, 7> kVerifiedVersions = {
        "1.26.60", "1.26.61", "1.26.62", "1.26.63", "1.26.64", "1.26.65", "1.26.66",
    };
    for (auto v : kVerifiedVersions) {
        if (version.find(v) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

bool RenderHooks::initialize() {
    std::lock_guard<std::mutex> lock(mMutex);
    if (mHooksInstalled.load(std::memory_order_acquire)) {
        return true;
    }

    void *mcHandle = dlopen(kMinecraftLib.data(), RTLD_NOW | RTLD_NOLOAD);
    if (mcHandle) {
        dlclose(mcHandle);
        return tryInstallMinecraftHooks();
    }

    // libminecraftpe.so not yet loaded during preload phase; hook dlopen to attach on load
    if (!gDlopenHookHandle.installed()) {
        void *libdl = dlopen("libdl.so", RTLD_NOW);
        if (libdl) {
            void *dlopenAddr = dlsym(libdl, "dlopen");
            if (dlopenAddr) {
                gDlopenHookHandle = pl::memory::HookHandle(
                    dlopenAddr,
                    reinterpret_cast<pl::memory::FuncPtr>(dlopenDetour),
                    reinterpret_cast<pl::memory::FuncPtr *>(&gDlopenOriginal));
            }
            dlclose(libdl);
        }
    }
    return true;
}

void RenderHooks::shutdown() {
    std::lock_guard<std::mutex> lock(mMutex);
    gDlopenHookHandle.reset();
    gHookHandles.clear();
    mHooksInstalled.store(false, std::memory_order_release);
    mClientInstance.store(nullptr, std::memory_order_release);
    gContainerDepth.store(0, std::memory_order_release);
    if (mChat) mChat->reset();
}

HookStatusSnapshot RenderHooks::status() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mStatus;
}

void *RenderHooks::dlopenDetour(const char *filename, int flags) {
    void *handle = gDlopenOriginal ? gDlopenOriginal(filename, flags) : nullptr;
    if (handle && filename && !(flags & RTLD_NOLOAD) && !gResolvingInDlopen &&
        std::strstr(filename, "libminecraftpe.so") != nullptr) {
        gResolvingInDlopen = true;
        instance().onMinecraftLibraryLoaded();
        gResolvingInDlopen = false;
    }
    return handle;
}

void RenderHooks::onMinecraftLibraryLoaded() {
    std::lock_guard<std::mutex> lock(mMutex);
    if (!mHooksInstalled.load(std::memory_order_acquire)) {
        tryInstallMinecraftHooks();
    }
}

bool RenderHooks::tryInstallMinecraftHooks() {
    HookStatusSnapshot snap;
    snap.detectedMcVersion = "1.26.6x (pending VersionString)";

    // 1. Primary Shared Text Pipeline via RTTI VTable ("24MinecraftUIRenderContext")
    uintptr_t drawTextAddr = pl::memory::resolveVtableFunction(
        "24MinecraftUIRenderContext", kVtDrawText, kMinecraftLib);
    if (!drawTextAddr) {
        drawTextAddr = pl::memory::resolveSignature(kSigDrawText, kMinecraftLib);
    }
    const uintptr_t getLineLengthAddr = pl::memory::resolveVtableFunction(
        "24MinecraftUIRenderContext", kVtGetLineLength, kMinecraftLib);
    const uintptr_t fillRectAddr = pl::memory::resolveVtableFunction(
        "24MinecraftUIRenderContext", kVtFillRectangle, kMinecraftLib);
    const uintptr_t finishAddr = pl::memory::resolveVtableFunction(
        "24MinecraftUIRenderContext", kVtFinish, kMinecraftLib);

    snap.drawTextHooked = installTrackedHook(
        drawTextAddr, reinterpret_cast<void *>(drawTextDetour),
        reinterpret_cast<void **>(&gDrawTextOriginal), "MinecraftUIRenderContext::drawText");

    snap.getLineLengthHooked = installTrackedHook(
        getLineLengthAddr, reinterpret_cast<void *>(getLineLengthDetour),
        reinterpret_cast<void **>(&gGetLineLengthOriginal), "MinecraftUIRenderContext::getLineLength");

    if (finishAddr) {
        installTrackedHook(finishAddr, reinterpret_cast<void *>(finishDetour),
                           reinterpret_cast<void **>(&gFinishOriginal), "MinecraftUIRenderContext::finish");
    }

    // 2. Tessellator + ui_fill_color fast batching bindings + fillRectangle fallback
    BedrockTessellatorBindings bindings{};
    if (fillRectAddr) {
        bindings.fillRectangle = reinterpret_cast<BedrockTessellatorBindings::FillRectangleFn>(fillRectAddr);
        snap.fillRectResolved = true;
    }

    const uintptr_t tessBeginAddr = pl::memory::resolveSignature(kSigTessellatorBegin, kMinecraftLib);
    const uintptr_t tessColorAddr = pl::memory::resolveSignature(kSigTessellatorColor, kMinecraftLib);
    const uintptr_t tessVertexAddr = pl::memory::resolveSignature(kSigTessellatorVertex, kMinecraftLib);
    const uintptr_t renderMeshAddr = pl::memory::resolveSignature(kSigRenderMeshImmediately, kMinecraftLib);
    const uintptr_t matGroupFnAddr = pl::memory::resolveSignature(kSigRenderMaterialGroupCommon, kMinecraftLib);

    if (tessBeginAddr && tessColorAddr && tessVertexAddr && renderMeshAddr && matGroupFnAddr) {
        const uintptr_t matGroupPtr = resolveAdrpAddress(matGroupFnAddr);
        if (matGroupPtr) {
            void *groupObj = reinterpret_cast<void *>(matGroupPtr + kOffsetRenderMaterialGroup);
            auto **vt = *reinterpret_cast<void ***>(groupObj);
            if (vt && vt[kVtRenderMaterialGroupGetMaterial]) {
                using GetMaterialFn = McMaterialPtr (*)(void *, const McHashedString *);
                McHashedString name("ui_fill_color");
                gUiFillMaterial = reinterpret_cast<GetMaterialFn>(
                    vt[kVtRenderMaterialGroupGetMaterial])(groupObj, &name);
            }
        }
        if (gUiFillMaterial) {
            bindings.tessBegin = reinterpret_cast<BedrockTessellatorBindings::TessellatorBeginFn>(tessBeginAddr);
            bindings.tessColor = reinterpret_cast<BedrockTessellatorBindings::TessellatorColorFn>(tessColorAddr);
            bindings.tessVertex = reinterpret_cast<BedrockTessellatorBindings::TessellatorVertexFn>(tessVertexAddr);
            bindings.renderMesh = reinterpret_cast<BedrockTessellatorBindings::RenderMeshImmediatelyFn>(renderMeshAddr);
            bindings.uiFillMaterialPtr = &gUiFillMaterial;
            bindings.tessellatorReady = true;
            snap.tessellatorReady = true;
        }
    }

    if (mRenderer) {
        mRenderer->setBindings(bindings);
    }

    // If neither Tessellator nor fillRectangle resolved alongside drawText, abort safely
    if (!snap.drawTextHooked || (!snap.tessellatorReady && !snap.fillRectResolved)) {
        gHookHandles.clear();
        snap.state = CompatibilityState::UnsupportedOrFailed;
        snap.lastError = "Critical MinecraftUIRenderContext symbols unresolved on this Minecraft build";
        mStatus = snap;
        logRef().error("{}", snap.lastError);
        return false;
    }

    // 3. Secondary context hooks (DebugText, HoverBox, Chat, Containers, Options, GuiData, Version)
    const uintptr_t drawDebugAddr = pl::memory::resolveSignature(kSigDrawDebugText, kMinecraftLib);
    snap.drawDebugTextHooked = installTrackedHook(
        drawDebugAddr, reinterpret_cast<void *>(drawDebugTextDetour),
        reinterpret_cast<void **>(&gDrawDebugTextOriginal), "MinecraftUIRenderContext::drawDebugText");

    const uintptr_t hoverAddr = pl::memory::resolveVtableFunction(
        "17HoverTextRenderer", kVtRenderHoverBox, kMinecraftLib);
    snap.hoverBoxHooked = installTrackedHook(
        hoverAddr, reinterpret_cast<void *>(renderHoverBoxDetour),
        reinterpret_cast<void **>(&gRenderHoverBoxOriginal), "HoverTextRenderer::renderHoverBox");

    const uintptr_t chatOpenAddr = pl::memory::resolveSignature(kSigChatOpen, kMinecraftLib);
    const uintptr_t chatDtorAddr = pl::memory::resolveSignature(kSigChatDtor, kMinecraftLib);
    const bool chatOpenOk = installTrackedHook(
        chatOpenAddr, reinterpret_cast<void *>(chatOpenDetour),
        reinterpret_cast<void **>(&gChatOpenOriginal), "ChatScreen::open");
    const bool chatCloseOk = installTrackedHook(
        chatDtorAddr, reinterpret_cast<void *>(chatCloseDetour),
        reinterpret_cast<void **>(&gChatCloseOriginal), "ChatScreen::~ChatScreen");
    snap.chatHooksReady = chatOpenOk && chatCloseOk;

    const uintptr_t containerOpenAddr = pl::memory::resolveSignature(kSigContainerOpen, kMinecraftLib);
    const uintptr_t containerDtorAddr = pl::memory::resolveSignature(kSigContainerDtor, kMinecraftLib);
    const bool contOpenOk = installTrackedHook(
        containerOpenAddr, reinterpret_cast<void *>(containerOpenDetour),
        reinterpret_cast<void **>(&gContainerOpenOriginal), "ContainerScreenController::open");
    const bool contCloseOk = installTrackedHook(
        containerDtorAddr, reinterpret_cast<void *>(containerCloseDetour),
        reinterpret_cast<void **>(&gContainerCloseOriginal), "ContainerScreenController::~ContainerScreenController");
    snap.containerHooksReady = contOpenOk && contCloseOk;

    const uintptr_t optRenderAddr = pl::memory::resolveSignature(kSigControlOptionEditorRender, kMinecraftLib);
    snap.optionEditorHooked = installTrackedHook(
        optRenderAddr, reinterpret_cast<void *>(controlOptionRenderDetour),
        reinterpret_cast<void **>(&gOptionRenderOriginal), "ControlOptionEditor::render");

    const uintptr_t guiAddMsgAddr = pl::memory::resolveSignature(kSigGuiDataAddMessage, kMinecraftLib);
    snap.guiDataHooked = installTrackedHook(
        guiAddMsgAddr, reinterpret_cast<void *>(guiDataAddMessageDetour),
        reinterpret_cast<void **>(&gGuiDataAddMessageOriginal), "GuiData::addMessage");

    const uintptr_t verAddr = pl::memory::resolveSignature(kSigVersionString, kMinecraftLib);
    if (verAddr) {
        installTrackedHook(verAddr, reinterpret_cast<void *>(versionStringDetour),
                           reinterpret_cast<void **>(&gVersionOriginal), "VersionString");
    }

    const uintptr_t clientUpdAddr = pl::memory::resolveSignature(kSigClientInstanceUpdate, kMinecraftLib);
    if (clientUpdAddr) {
        installTrackedHook(clientUpdAddr, reinterpret_cast<void *>(clientUpdateDetour),
                           reinterpret_cast<void **>(&gClientUpdateOriginal), "ClientInstance::update");
    }

    snap.state = (snap.drawTextHooked && snap.getLineLengthHooked && snap.tessellatorReady)
                     ? CompatibilityState::VerifiedTarget
                     : CompatibilityState::CompatibleFallback;
    mStatus = snap;
    mHooksInstalled.store(true, std::memory_order_release);

    logRef().info("Hooks installed (drawText={}, getLineLength={}, tessellator={}, fillRect={}, chat={}, containers={})",
                  snap.drawTextHooked, snap.getLineLengthHooked, snap.tessellatorReady,
                  snap.fillRectResolved, snap.chatHooksReady, snap.containerHooksReady);
    return true;
}

RenderCategory RenderHooks::classifyCurrentContext(std::string_view text) const {
    if (gHoverTooltipDepth > 0) {
        return RenderCategory::ItemTooltip;
    }
    if (mChat) {
        if (mChat->isChatScreenOpen()) {
            if (mChat->isKnownPlayerName(text)) return RenderCategory::ChatPlayerName;
            if (mChat->isKnownChatText(text)) return RenderCategory::ChatHistory;
            return RenderCategory::ChatInput;
        }
        if (mChat->isKnownChatText(text)) {
            return RenderCategory::ChatMessage;
        }
        if (mChat->isKnownPlayerName(text)) {
            return RenderCategory::ChatPlayerName;
        }
    }
    if (gContainerDepth.load(std::memory_order_acquire) > 0) {
        return RenderCategory::Inventory;
    }
    if (gOptionEditorDepth > 0) {
        return RenderCategory::GameSettings;
    }
    if (!isPlayerInWorld(mClientInstance.load(std::memory_order_acquire))) {
        return RenderCategory::MainMenu;
    }
    return RenderCategory::OtherGameUi;
}

void RenderHooks::drawTextDetour(void *context, void *font, const UiRect &rect, std::string &&text,
                                 const UiColor &color, uint8_t alignment, float alpha,
                                 const UiTextMeasure &measure, const UiCaretMeasure &caret) {
    auto &self = instance();
    if (!gInsideShapedRender && self.mEnabled.load(std::memory_order_acquire) && self.mRenderer) {
        const bool hasMyanmar = MyanmarShaper::containsMyanmarOrExtended(text);
        const bool mightBeZawgyi = !hasMyanmar && MyanmarShaper::isLikelyZawgyi(text);
        if (hasMyanmar || mightBeZawgyi) {
            const RenderCategory cat = self.classifyCurrentContext(text);
            if (self.mRenderer->isCategoryEnabled(cat)) {
                void *screenContext = context ? *reinterpret_cast<void **>(
                    static_cast<std::byte *>(context) + kOffsetRenderContextScreenContext) : nullptr;
                gInsideShapedRender = true;
                const auto align = static_cast<HorizontalAlignment>(
                    alignment <= 2 ? alignment : 0);
                const bool handled = self.mRenderer->renderText(
                    context, screenContext, rect, text, color, alpha, align, measure, caret, cat);
                gInsideShapedRender = false;
                if (handled) {
                    return;
                }
            }
        }
    }

    if (gDrawTextOriginal) {
        gDrawTextOriginal(context, font, rect, std::move(text), color, alignment, alpha, measure, caret);
    }
}

float RenderHooks::getLineLengthDetour(void *context, void *font, const std::string &text,
                                       float fontSize, bool showColorSymbol) {
    auto &self = instance();
    if (!gInsideShapedRender && self.mEnabled.load(std::memory_order_acquire) && self.mRenderer) {
        const bool hasMyanmar = MyanmarShaper::containsMyanmarOrExtended(text);
        const bool mightBeZawgyi = !hasMyanmar && MyanmarShaper::isLikelyZawgyi(text);
        if (hasMyanmar || mightBeZawgyi) {
            const RenderCategory cat = self.classifyCurrentContext(text);
            if (self.mRenderer->isCategoryEnabled(cat)) {
                return self.mRenderer->measureWidth(text, cat, fontSize, showColorSymbol);
            }
        }
    }
    return gGetLineLengthOriginal ? gGetLineLengthOriginal(context, font, text, fontSize, showColorSymbol) : 0.0f;
}

void RenderHooks::drawDebugTextDetour(void *context, const UiRect &rect, std::string &&text,
                                      const UiColor &color, float alpha, uint8_t alignment,
                                      const UiTextMeasure &measure, const UiCaretMeasure &caret) {
    auto &self = instance();
    if (!gInsideShapedRender && self.mEnabled.load(std::memory_order_acquire) && self.mRenderer) {
        if (MyanmarShaper::containsMyanmarOrExtended(text)) {
            const RenderCategory cat = self.classifyCurrentContext(text);
            if (self.mRenderer->isCategoryEnabled(cat)) {
                void *screenContext = context ? *reinterpret_cast<void **>(
                    static_cast<std::byte *>(context) + kOffsetRenderContextScreenContext) : nullptr;
                gInsideShapedRender = true;
                const auto align = static_cast<HorizontalAlignment>(alignment <= 2 ? alignment : 0);
                const bool handled = self.mRenderer->renderText(
                    context, screenContext, rect, text, color, alpha, align, measure, caret, cat);
                gInsideShapedRender = false;
                if (handled) return;
            }
        }
    }
    if (gDrawDebugTextOriginal) {
        gDrawDebugTextOriginal(context, rect, std::move(text), color, alpha, alignment, measure, caret);
    }
}

void RenderHooks::finishDetour(void *context) {
    if (gFinishOriginal) {
        gFinishOriginal(context);
    }
}

void RenderHooks::renderHoverBoxDetour(void *self, void *context, void *client, void *area, float value) {
    ++gHoverTooltipDepth;
    if (gRenderHoverBoxOriginal) {
        gRenderHoverBoxOriginal(self, context, client, area, value);
    }
    if (gHoverTooltipDepth > 0) --gHoverTooltipDepth;
}

void *RenderHooks::chatOpenDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) {
    if (auto *chat = instance().mChat) chat->onChatScreenOpened();
    return gChatOpenOriginal ? gChatOpenOriginal(a, b, c, d, e, f, g, h) : nullptr;
}

void *RenderHooks::chatCloseDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) {
    if (auto *chat = instance().mChat) chat->onChatScreenClosed();
    return gChatCloseOriginal ? gChatCloseOriginal(a, b, c, d, e, f, g, h) : nullptr;
}

void *RenderHooks::containerOpenDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) {
    gContainerDepth.fetch_add(1, std::memory_order_acq_rel);
    return gContainerOpenOriginal ? gContainerOpenOriginal(a, b, c, d, e, f, g, h) : nullptr;
}

void *RenderHooks::containerCloseDetour(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) {
    int cur = gContainerDepth.load(std::memory_order_acquire);
    while (cur > 0 && !gContainerDepth.compare_exchange_weak(cur, cur - 1, std::memory_order_acq_rel)) {
    }
    return gContainerCloseOriginal ? gContainerCloseOriginal(a, b, c, d, e, f, g, h) : nullptr;
}

void RenderHooks::controlOptionRenderDetour(void *self, void *ctx, void *a2, void *a3, void *a4, void *a5) {
    ++gOptionEditorDepth;
    if (gOptionRenderOriginal) {
        gOptionRenderOriginal(self, ctx, a2, a3, a4, a5);
    }
    if (gOptionEditorDepth > 0) --gOptionEditorDepth;
}

void RenderHooks::guiDataAddMessageDetour(void *guiData, void *guiMessage, int32_t profanityContext) {
    if (guiMessage && instance().mChat) {
        const auto *base = static_cast<const std::byte *>(guiMessage);
        const auto &body = *reinterpret_cast<const std::string *>(base + kOffsetGuiMessageBody);
        const auto &full = *reinterpret_cast<const std::string *>(base + kOffsetGuiMessageFullString);
        instance().mChat->recordGuiMessage(full, body);
    }
    if (gGuiDataAddMessageOriginal) {
        gGuiDataAddMessageOriginal(guiData, guiMessage, profanityContext);
    }
}

std::string RenderHooks::versionStringDetour(void *self) {
    std::string ver = gVersionOriginal ? gVersionOriginal(self) : std::string{};
    if (!ver.empty()) {
        auto &hooks = instance();
        std::lock_guard<std::mutex> lock(hooks.mMutex);
        hooks.mStatus.detectedMcVersion = ver;
        if (!hooks.isVersionSupportedRange(ver) &&
            hooks.mStatus.state == CompatibilityState::VerifiedTarget) {
            hooks.mStatus.state = CompatibilityState::CompatibleFallback;
        }
    }
    return ver;
}

void *RenderHooks::clientUpdateDetour(void *clientInstance, bool arg) {
    instance().mClientInstance.store(clientInstance, std::memory_order_release);
    return gClientUpdateOriginal ? gClientUpdateOriginal(clientInstance, arg) : nullptr;
}

} // namespace myanmar_unicode
