# Myanmar Unicode Native Mod for LeviLauncher

Minecraft Bedrock Edition (Android `arm64-v8a`) 1.26.60 – 1.26.66 အတွက် **HarfBuzz + FreeType** OpenType Shaping Engine အခြေခံ **Myanmar Unicode Native Mod (`preload-native`)** ဖြစ်ပါသည်။

---

## 1. Project Overview

- **Mod ID:** `myanmar_unicode`
- **Mod Name:** Myanmar Unicode Support
- **Author:** MyanmarMod
- **Version:** `0.1.0`
- **Type:** `preload-native` (LeviLauncher / `preloader-android` `0.2.3`)
- **Architecture:** `arm64-v8a` (with 16 KB page-size alignment `-Wl,-z,max-page-size=16384`)
- **Language / Build:** C++20 / CMake / Ninja
- **Text Shaping & Rasterization:** HarfBuzz `10.2.0` + FreeType `VER-2-13-3`
- **Default Bundled Font:** `NotoSansMyanmar-Regular.ttf` (SIL Open Font License — `assets/fonts/OFL.txt`)
- **Output Package:** `myanmar_unicode-0.1.0-arm64-v8a.levipack`

---

## 2. Features

- **Full HarfBuzz OpenType Shaping Engine:**
  - Myanmar Unicode (`U+1000..U+109F`, `U+AA60..U+AA7F`, `U+A9E0..U+A9FF`)
  - Kinzi (`င်္`), Virama stacked consonants (`္`), Medial Ya/Ra/Wa/Ha (`ျ`, `ြ`, `ွ`, `ှ`), pre-base vowel `ေ`, Asat (`်`), Aukmyit (`့`), Visarga (`း`)
  - Mixed Myanmar + English + Numbers + Minecraft `§` color & formatting codes (`§0..§g`, `§l`, `§o`, `§r`)
  - Optional Zawgyi-to-Unicode auto-detection & normalization
  - Syllable-aware line wrapping and accurate `getLineLength` measurement
- **Shared Minecraft UI Rendering Integration (`24MinecraftUIRenderContext`):**
  - Hooks Minecraft's shared UI text pipeline (`drawText`, `getLineLength`, `drawDebugText`, `finish`) rather than patching individual screens one by one, covering Main Menu, Play, Worlds, Create/Edit World, Settings, Marketplace, Inventory, Crafting, Containers, Chat, Item Tooltips, Dialogs, Scoreboard, and Titles.
  - Batches rasterized anti-aliased glyph spans using Minecraft's `Tessellator` (`QuadList` + `ui_fill_color`) with automatic fallback to `MinecraftUIRenderContext::fillRectangle`.
- **Chat & IME Support:**
  - Preserves Android IME UTF-8 commits (`pl::input::registerTextInputCallback` / `registerKeyCallback`) and keeps outgoing `TextPacket` payloads in original Unicode.
- **LeviLauncher Mod Menu & Touch Font Manager:**
  - Six Mod Menu modules: `General`, `Chat`, `Items`, `All Screens`, `Font Manager`, and `Advanced`.
  - Import custom `.ttf` / `.otf` fonts via path input or the touch-interactive in-game Font Browser scanning `/sdcard/Fonts`, `/sdcard/Download`, `/sdcard/Documents`, and `<data>/import`.
  - Live Myanmar sample preview, per-category font assignment, safe font deletion, and persistent JSON config (`config.json` + `config.schema.json`).

---

## 3. Supported Minecraft Versions & Compatibility Status

- **Target Range:** Minecraft Bedrock Android `arm64-v8a` `1.26.60` – `1.26.66`.
- **Verification Basis:** Hook VTable indices (`24MinecraftUIRenderContext`, `17HoverTextRenderer`) and ARM64 byte signatures are derived from the open-source `QYCottage/BedrockTools` `1.26.6X` definitions and `LiteLDev/preloader-android` `0.2.3`.
- **Important Honesty Note:**
  - C++20 HarfBuzz shaping, FreeType font loading/import/deletion, and config serialization/migration unit tests (`shaping_test`, `font_test`, `config_test`) are compiled and verified on Linux.
  - Because Minecraft Bedrock's proprietary `libminecraftpe.so` APK binary and an Android device running LeviLauncher are not present in the build sandbox, **live in-game Android runtime rendering across 1.26.60–1.26.66 must be verified on your Android device** after downloading the `.levipack` artifact from GitHub Actions.
  - On any version where critical `MinecraftUIRenderContext` symbols fail to resolve, `RenderHooks` safely disables itself instead of crashing the game.

---

## 4. Known Limitations

- **Android System File Picker (`ACTION_OPEN_DOCUMENT`):** Calling Android's SAF `startActivityForResult` from a native mod requires `onActivityResult` handling inside the host LeviLauncher APK. Because the APK cannot be modified from a preload mod, this mod provides **both** a direct `.ttf`/`.otf` path field in Levi Mod Menu and an **in-game Touch Font Browser** that scans `/sdcard/Fonts`, `/sdcard/Download`, `/sdcard/Documents`, and `<mod_data>/import`.
- **Per-Screen Classification Granularity:** Because `MinecraftUIRenderContext` is a shared pipeline, Chat, Item Tooltips, Containers/Inventory, Settings Option Editors, and Main Menu vs In-World UI are distinguished via verified runtime hooks (`ChatScreen`, `GuiData`, `HoverTextRenderer`, `ContainerScreenController`, `ControlOptionEditor`, `ClientInstance`). Sub-screens without distinct verified signatures share the `Other Screens` category.

---

## 5. GitHub Actions Build Instructions

1. Push this repository to GitHub (`main` or `master` branch, or tag `v0.1.0`).
2. Open the **Actions** tab in your GitHub repository.
3. Select **Build Myanmar Unicode Mod (Android arm64-v8a)** and click **Run workflow** (`workflow_dispatch`) or push a commit.
4. Once all steps succeed, download the workflow artifact named **`myanmar_unicode-0.1.0-arm64-v8a`**, which contains:
   - `myanmar_unicode-0.1.0-arm64-v8a.levipack`

### Local Build Requirements (Optional)
- CMake `>= 3.22`, Ninja, Python 3, Android SDK (`android-28`), Android NDK (`28.2.13676358`)
- Run: `./scripts/build_android.sh` (Linux/macOS) or `./scripts/package.ps1` (Windows)

---

## 6. Installation & Usage in LeviLauncher

1. **Install `.levipack`:**
   - Download `myanmar_unicode-0.1.0-arm64-v8a.levipack` to your Android device.
   - Open **LeviLauncher** → **Mods** → **Import / Install Mod** and select `myanmar_unicode-0.1.0-arm64-v8a.levipack`.
2. **Enable Mod:**
   - Toggle **Myanmar Unicode Support (`0.1.0`)** ON in LeviLauncher's mod list and launch Minecraft Bedrock (`1.26.60`–`1.26.66`).
3. **Open Levi Mod Menu:**
   - Tap the LeviLauncher Mod Menu button in-game. You will see 6 modules under **Myanmar Unicode**:
     - **General:** Master ON/OFF, Font Size, Text Scale, Line Spacing, Offsets, Drop Shadow, Zawgyi Auto-Convert.
     - **Chat:** Chat Rendering ON/OFF, Chat Input, Messages, Player Names, History, Chat Font & Size.
     - **Items:** Item Rendering ON/OFF, Item Names, Descriptions, Tooltips, Item Font & Size.
     - **All Screens:** Master toggle and sub-toggles for Main Menu, Play, World, Create/Edit World, Inventory, Crafting, Settings, Marketplace, and Dialogs.
     - **Font Manager:** Toggle ON to open the Touch Font Browser & Preview overlay, or paste a `.ttf`/`.otf` path and toggle **Import Font From Path**.
     - **Advanced:** Debug logging, clear/rebuild glyph cache, reset all settings, and live Engine/Hook/Version diagnostics.

---

## 7. Troubleshooting

- **မြန်မာစာ မပေါ်ပါက (Text not shaping):** Check `Myanmar Unicode: General` is enabled, verify `Advanced -> Engine & Hook Status` reports `Active`, and confirm your Minecraft version is `1.26.60`–`1.26.66`.
- **Custom Font တွင် စာလုံးပျောက်ပါက:** Invalid or partial fonts automatically fall back to `NotoSansMyanmar-Regular.ttf` for missing glyphs, or you can tap **Reset Noto Default** in `Font Manager`.
- **Storage Scan တွင် Font မတွေ့ပါက:** Grant Storage/All Files permission to LeviLauncher or copy your `.ttf`/`.otf` font to `/sdcard/Download` or paste the exact path in `Font Manager -> Font File Path`.
