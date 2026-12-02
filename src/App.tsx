import React, { useEffect, useMemo, useRef, useState } from "react";
import {
  Check,
  Copy,
  Download,
  FileCode2,
  FolderOpen,
  Layers,
  MessageSquare,
  Monitor,
  Package,
  RotateCcw,
  Settings,
  ShieldCheck,
  Sliders,
  Trash2,
  Type,
} from "lucide-react";

type TabId = "preview" | "config" | "build";

type ScreenKey =
  | "main_menu"
  | "play_worlds"
  | "create_edit"
  | "settings"
  | "inventory"
  | "chat"
  | "marketplace";

interface ModConfig {
  version: number;
  enabled: boolean;
  enableTextRendering: boolean;
  defaultFont: string;
  fontSize: number;
  textScale: number;
  lineSpacing: number;
  horizontalOffset: number;
  verticalOffset: number;
  renderShadow: boolean;
  zawgyiAutoConvert: boolean;

  enableChatRendering: boolean;
  enableChatInput: boolean;
  enableChatMessages: boolean;
  enableChatPlayerNames: boolean;
  enableChatHistory: boolean;
  chatFont: string;
  chatFontSize: number;
  chatLineSpacing: number;

  enableItemRendering: boolean;
  enableItemNames: boolean;
  enableItemDescriptions: boolean;
  enableItemTooltips: boolean;
  itemFont: string;
  itemFontSize: number;

  enableOtherScreensRendering: boolean;
  enableMainMenuText: boolean;
  enablePlayScreenText: boolean;
  enableWorldScreenText: boolean;
  enableCreateWorldText: boolean;
  enableEditWorldText: boolean;
  enableInventoryText: boolean;
  enableCraftingText: boolean;
  enableGameSettingsText: boolean;
  enableMarketplaceText: boolean;
  enableDialogPopupText: boolean;
  enableOtherGameUiText: boolean;
  otherScreenFont: string;
  otherScreenFontSize: number;

  importedFonts: string[];
  lastImportPath: string;

  debugLogging: boolean;
  glyphCacheCapacity: number;
  preferTessellatorBatching: boolean;
}

interface UploadedFont {
  filename: string;
  family: string;
  sizeBytes: number;
}

const DEFAULT_CONFIG: ModConfig = {
  version: 1,
  enabled: true,
  enableTextRendering: true,
  defaultFont: "NotoSansMyanmar-Regular.ttf",
  fontSize: 16,
  textScale: 1.0,
  lineSpacing: 1.15,
  horizontalOffset: 0,
  verticalOffset: 0,
  renderShadow: true,
  zawgyiAutoConvert: false,

  enableChatRendering: true,
  enableChatInput: true,
  enableChatMessages: true,
  enableChatPlayerNames: true,
  enableChatHistory: true,
  chatFont: "",
  chatFontSize: 15,
  chatLineSpacing: 1.15,

  enableItemRendering: true,
  enableItemNames: true,
  enableItemDescriptions: true,
  enableItemTooltips: true,
  itemFont: "",
  itemFontSize: 14,

  enableOtherScreensRendering: true,
  enableMainMenuText: true,
  enablePlayScreenText: true,
  enableWorldScreenText: true,
  enableCreateWorldText: true,
  enableEditWorldText: true,
  enableInventoryText: true,
  enableCraftingText: true,
  enableGameSettingsText: true,
  enableMarketplaceText: true,
  enableDialogPopupText: true,
  enableOtherGameUiText: true,
  otherScreenFont: "",
  otherScreenFontSize: 15,

  importedFonts: [],
  lastImportPath: "",

  debugLogging: false,
  glyphCacheCapacity: 2048,
  preferTessellatorBatching: true,
};

const MC_COLORS: Record<string, string> = {
  "0": "#111827",
  "1": "#3b82f6",
  "2": "#22c55e",
  "3": "#06b6d4",
  "4": "#ef4444",
  "5": "#c084fc",
  "6": "#f59e0b",
  "7": "#9ca3af",
  "8": "#6b7280",
  "9": "#60a5fa",
  a: "#4ade80",
  b: "#38bdf8",
  c: "#f87171",
  d: "#e879f9",
  e: "#facc15",
  f: "#f8fafc",
  g: "#fcd34d",
};

interface McSpan {
  text: string;
  color: string;
  bold: boolean;
  italic: boolean;
}

function parseMinecraftText(input: string): McSpan[] {
  const spans: McSpan[] = [];
  let color = "#f8fafc";
  let bold = false;
  let italic = false;
  let buffer = "";

  const flush = () => {
    if (buffer.length > 0) {
      spans.push({ text: buffer, color, bold, italic });
      buffer = "";
    }
  };

  for (let i = 0; i < input.length; i += 1) {
    const ch = input[i];
    if (ch === "§" && i + 1 < input.length) {
      const code = input[i + 1].toLowerCase();
      flush();
      if (MC_COLORS[code]) {
        color = MC_COLORS[code];
        bold = false;
        italic = false;
      } else if (code === "l") {
        bold = true;
      } else if (code === "o") {
        italic = true;
      } else if (code === "r") {
        color = "#f8fafc";
        bold = false;
        italic = false;
      }
      i += 1;
      continue;
    }
    buffer += ch;
  }
  flush();
  return spans;
}

function containsMyanmar(text: string): boolean {
  for (const ch of text) {
    const cp = ch.codePointAt(0) ?? 0;
    if (
      (cp >= 0x1000 && cp <= 0x109f) ||
      (cp >= 0xa9e0 && cp <= 0xa9ff) ||
      (cp >= 0xaa60 && cp <= 0xaa7f)
    ) {
      return true;
    }
  }
  return false;
}

function detectLikelyZawgyi(text: string): boolean {
  // Common Zawgyi-only codepoints (e.g., U+1031 before consonant isn't proof alone,
  // but Zawgyi PUA / U+103B..103E variants U+107D..1097 or U+1060..1097 glyph forms)
  for (const ch of text) {
    const cp = ch.codePointAt(0) ?? 0;
    if (
      (cp >= 0x1060 && cp <= 0x1097 && cp !== 0x1090 && cp !== 0x1091 && cp !== 0x1092) ||
      cp === 0x1033 ||
      cp === 0x1034 ||
      cp === 0x103f
    ) {
      if (cp !== 0x103f) return true;
    }
  }
  return false;
}

function countMyanmarCodepoints(text: string): number {
  let count = 0;
  for (const ch of text) {
    const cp = ch.codePointAt(0) ?? 0;
    if (
      (cp >= 0x1000 && cp <= 0x109f) ||
      (cp >= 0xa9e0 && cp <= 0xa9ff) ||
      (cp >= 0xaa60 && cp <= 0xaa7f)
    ) {
      count += 1;
    }
  }
  return count;
}

const SCREEN_SAMPLES: Record<
  ScreenKey,
  {
    label: string;
    configToggleKey: keyof ModConfig;
    lines: { role: string; text: string }[];
    defaultInput: string;
  }
> = {
  main_menu: {
    label: "Main Menu",
    configToggleKey: "enableMainMenuText",
    lines: [
      { role: "Title Banner", text: "§eမင်္ဂလာပါ — Minecraft Bedrock မြန်မာဘာသာ" },
      { role: "Primary Action", text: "§aကစားမည် (Play)" },
      { role: "Settings Button", text: "§fပြင်ဆင်မှုများ (Settings)" },
      { role: "Marketplace Button", text: "§6ဈေးကွက် (Marketplace)" },
    ],
    defaultInput: "§aကစားမည် — မြန်မာ Unicode စနစ် အဆင်သင့်ဖြစ်ပါပြီ",
  },
  play_worlds: {
    label: "Play / World List",
    configToggleKey: "enablePlayScreenText",
    lines: [
      { role: "World Title", text: "§bရွှေမြန်မာ ရှင်သန်ရေးကမ္ဘာ (Survival)" },
      { role: "World Subtitle", text: "§7ဖန်တီးမှုမုဒ် · ဗားရှင်း 1.26.66 · ၂၀၂၆ ခုနှစ်" },
      { role: "Realm Status", text: "§aအွန်လိုင်းသူငယ်ချင်းများ (၃ ဦး ကစားနေသည်)" },
      { role: "Create CTA", text: "§fကမ္ဘာအသစ် ဖန်တီးရန်" },
    ],
    defaultInput: "§bကျွန်တော်တို့၏ မြို့တော်ကမ္ဘာ — ရှင်သန်ရေးမုဒ်",
  },
  create_edit: {
    label: "Create / Edit World",
    configToggleKey: "enableCreateWorldText",
    lines: [
      { role: "Section Header", text: "§eကမ္ဘာအသစ် ဖန်တီးခြင်း (Create New World)" },
      { role: "World Name Field", text: "§fကမ္ဘာအမည်: §aပုဂံမြို့တော်သစ်" },
      { role: "Game Mode", text: "§fကစားနည်း: §bရှင်သန်ရေး (Survival) / ဖန်တီးမှု (Creative)" },
      { role: "Difficulty", text: "§fအခက်အခဲ: §6ပုံမှန် (Normal)" },
    ],
    defaultInput: "ကမ္ဘာအမည်: ပုဂံမြို့တော် · ခက်ခဲမှု: ပုံမှန်",
  },
  settings: {
    label: "Game Settings",
    configToggleKey: "enableGameSettingsText",
    lines: [
      { role: "Settings Category", text: "§eဂိမ်းဆက်တင်များ — အသံနှင့် ဂရပ်ဖစ်" },
      { role: "Video Option", text: "§fမြင်ကွင်းအကွာအဝေး: §a12 Chunks" },
      { role: "Controls Option", text: "§fထိတွေ့ခလုတ် အရွယ်အစား: §b65%" },
      { role: "Accessibility", text: "§fမြန်မာ Unicode ဖောင့် စနစ်: §aဖွင့်ထားသည်" },
    ],
    defaultInput: "§fထိန်းချုပ်မှုများနှင့် ဘာသာစကား ဆက်တင်",
  },
  inventory: {
    label: "Inventory & Tooltips",
    configToggleKey: "enableInventoryText",
    lines: [
      { role: "Item Name", text: "§bစိန်ဓားရှည် (Diamond Sword)" },
      { role: "Enchantment 1", text: "§dထက်မြက်မှု IV (Sharpness IV)" },
      { role: "Enchantment 2", text: "§dမီးလောင်စေမှု II (Fire Aspect II)" },
      { role: "Tooltip Lore", text: "§7တိုက်ခိုက်အား +7 · တာရှည်ခံမှု ၁၅၆၁" },
    ],
    defaultInput: "§6ရွှေပန်းသီး (Enchanted Golden Apple) §7+§aအားဖြည့်ဆေး",
  },
  chat: {
    label: "Chat & IME Input",
    configToggleKey: "enableChatMessages",
    lines: [
      { role: "Player Join", text: "§e[AungMin] ဂိမ်းထဲသို့ ဝင်ရောက်လာပါပြီ။" },
      { role: "Chat Line 1", text: "§f<§aသီဟ§f> မင်္ဂလာပါ ညီအစ်ကိုတို့ အိမ်ဆောက်ကြရအောင်!" },
      { role: "Chat Line 2", text: "§f<§bမေသူ§f> ကျောက်မီးသွေးနဲ့ သံရိုင်းတွေ ရပြီနော်။" },
      { role: "IME Compose", text: "§7[Android IME] §fမြန်မာစာ ရိုက်ထည့်နေသည်..." },
    ],
    defaultInput: "§f<§aကစားသမား§f> မြန်မာ Unicode စာသား မှန်ကန်စွာ ပေါ်ပါပြီ!",
  },
  marketplace: {
    label: "Marketplace & Dialogs",
    configToggleKey: "enableMarketplaceText",
    lines: [
      { role: "Dialog Title", text: "§eအတည်ပြုချက် (Confirmation)" },
      { role: "Dialog Body", text: "§fဤ Texture Pack ကို ဒေါင်းလုဒ်ဆွဲရန် သေချာပါသလား?" },
      { role: "Marketplace Tag", text: "§6မြန်မာ့ရိုးရာ ဗိသုကာ မြို့တော် Pack" },
      { role: "Dialog Button", text: "§aဒေါင်းလုဒ်လုပ်မည် (Download)" },
    ],
    defaultInput: "§eသတိပေးချက်: §fကမ္ဘာဖိုင်ကို သိမ်းဆည်းပြီးပါပြီ။",
  },
};

const TARGET_VERSIONS = [
  "1.26.60",
  "1.26.61",
  "1.26.62",
  "1.26.63",
  "1.26.64",
  "1.26.65",
  "1.26.66",
];

function RenderedMinecraftLine({
  text,
  fontFamily,
  fontSize,
  lineSpacing,
  renderShadow,
  enabled,
}: {
  text: string;
  fontFamily: string;
  fontSize: number;
  lineSpacing: number;
  renderShadow: boolean;
  enabled: boolean;
}) {
  const spans = useMemo(() => parseMinecraftText(text), [text]);

  return (
    <div
      className={enabled ? "myanmar-opentype" : ""}
      style={{
        fontFamily: enabled
          ? `"${fontFamily}", "BundledNotoMyanmar", sans-serif`
          : `"JetBrains Mono", monospace`,
        fontSize: `${fontSize}px`,
        lineHeight: lineSpacing,
        textShadow: renderShadow ? "1.5px 1.5px 0px rgba(0,0,0,0.85)" : "none",
      }}
    >
      {spans.map((span, idx) => (
        <span
          key={idx}
          style={{
            color: span.color,
            fontWeight: span.bold ? 700 : 400,
            fontStyle: span.italic ? "italic" : "normal",
          }}
        >
          {enabled ? span.text : span.text.replace(/[\u1000-\u109F\uAA60-\uAA7F]/g, "□")}
        </span>
      ))}
    </div>
  );
}

export default function App() {
  const [activeTab, setActiveTab] = useState<TabId>("preview");
  const [config, setConfig] = useState<ModConfig>(DEFAULT_CONFIG);
  const [selectedScreen, setSelectedScreen] = useState<ScreenKey>("chat");
  const [sampleInput, setSampleInput] = useState<string>(SCREEN_SAMPLES.chat.defaultInput);
  const [uploadedFonts, setUploadedFonts] = useState<UploadedFont[]>([]);
  const [activePreviewFontFamily, setActivePreviewFontFamily] =
    useState<string>("BundledNotoMyanmar");
  const [fontError, setFontError] = useState<string | null>(null);
  const [copiedJson, setCopiedJson] = useState(false);
  const fileInputRef = useRef<HTMLInputElement | null>(null);

  useEffect(() => {
    setSampleInput(SCREEN_SAMPLES[selectedScreen].defaultInput);
  }, [selectedScreen]);

  const jsonOutput = useMemo(() => JSON.stringify(config, null, 2), [config]);

  const handleScreenToggleCheck = (screen: ScreenKey): boolean => {
    if (!config.enabled || !config.enableTextRendering) return false;
    if (screen === "chat") return config.enableChatRendering && config.enableChatMessages;
    if (screen === "inventory") return config.enableItemRendering && config.enableInventoryText;
    return Boolean(config[SCREEN_SAMPLES[screen].configToggleKey]) && config.enableOtherScreensRendering;
  };

  const handleFontUpload = async (e: React.ChangeEvent<HTMLInputElement>) => {
    setFontError(null);
    const files = e.target.files;
    if (!files || files.length === 0) return;
    const file = files[0];
    const lower = file.name.toLowerCase();
    if (!lower.endsWith(".ttf") && !lower.endsWith(".otf")) {
      setFontError("Only TrueType (.ttf) or OpenType (.otf) font files are supported.");
      return;
    }

    try {
      const buffer = await file.arrayBuffer();
      const view = new DataView(buffer);
      if (buffer.byteLength < 12) {
        setFontError("File is too small to be a valid SFNT font.");
        return;
      }
      const tag = view.getUint32(0, false);
      const validHeader =
        tag === 0x00010000 || tag === 0x4f54544f || tag === 0x74727565 || tag === 0x74746366;
      if (!validHeader) {
        setFontError("Invalid SFNT header (expected TTF/OTF signature).");
        return;
      }

      const familyName = `Uploaded_${file.name.replace(/[^a-zA-Z0-9]/g, "_")}_${Date.now()}`;
      const face = new FontFace(familyName, buffer);
      await face.load();
      document.fonts.add(face);

      setUploadedFonts((prev) => {
        const filtered = prev.filter((f) => f.filename !== file.name);
        return [...filtered, { filename: file.name, family: familyName, sizeBytes: file.size }];
      });
      setActivePreviewFontFamily(familyName);
      setConfig((prev) => ({
        ...prev,
        defaultFont: file.name,
        importedFonts: Array.from(new Set([...prev.importedFonts, file.name])),
      }));
    } catch (err) {
      setFontError(err instanceof Error ? err.message : "Failed to parse font binary.");
    } finally {
      e.target.value = "";
    }
  };

  const handleRemoveUploadedFont = (filename: string) => {
    setUploadedFonts((prev) => prev.filter((f) => f.filename !== filename));
    setConfig((prev) => {
      const nextImported = prev.importedFonts.filter((n) => n !== filename);
      const nextDefault =
        prev.defaultFont === filename ? "NotoSansMyanmar-Regular.ttf" : prev.defaultFont;
      if (nextDefault === "NotoSansMyanmar-Regular.ttf") {
        setActivePreviewFontFamily("BundledNotoMyanmar");
      }
      return {
        ...prev,
        defaultFont: nextDefault,
        importedFonts: nextImported,
      };
    });
  };

  const handleDownloadConfig = () => {
    const blob = new Blob([jsonOutput + "\n"], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "config.json";
    a.click();
    URL.revokeObjectURL(url);
  };

  const handleCopyJson = async () => {
    await navigator.clipboard.writeText(jsonOutput);
    setCopiedJson(true);
    setTimeout(() => setCopiedJson(false), 1800);
  };

  const resetAll = () => {
    setConfig(DEFAULT_CONFIG);
    setActivePreviewFontFamily("BundledNotoMyanmar");
    setUploadedFonts([]);
    setFontError(null);
  };

  const availableFontOptions = [
    "NotoSansMyanmar-Regular.ttf",
    ...config.importedFonts.filter((f) => f !== "NotoSansMyanmar-Regular.ttf"),
  ];

  const myanmarCount = countMyanmarCodepoints(sampleInput);
  const utf8Bytes = new TextEncoder().encode(sampleInput).length;
  const zawgyiWarning = detectLikelyZawgyi(sampleInput);
  const effectiveFontSize = Math.round(config.fontSize * config.textScale);
  const activeScreenEnabled = handleScreenToggleCheck(selectedScreen);

  return (
    <div className="min-h-screen bg-[#0b0e14] text-slate-100 flex flex-col">
      {/* 3-Zone Top Header Bar */}
      <header className="sticky top-0 z-30 border-b border-white/10 bg-[#0e121a]/95 backdrop-blur">
        <div className="max-w-7xl mx-auto px-4 sm:px-6 h-16 flex items-center justify-between gap-4">
          {/* Left: Brand */}
          <div className="flex items-center gap-3 min-w-0">
            <img
              src="/src/assets/images/myanmar_mod_icon_1796229540919.jpg"
              alt="Myanmar Unicode Mod Icon"
              className="w-9 h-9 rounded-md border border-emerald-500/40 object-cover shrink-0"
            />
            <div className="min-w-0">
              <h1 className="text-sm sm:text-base font-semibold tracking-tight text-slate-100 truncate">
                Myanmar Unicode Mod Studio
              </h1>
              <p className="text-xs font-mono text-slate-400 truncate">
                myanmar_unicode · preload-native · v0.1.0 · arm64-v8a
              </p>
            </div>
          </div>

          {/* Center: Navigation Tabs */}
          <nav className="flex items-center gap-1 bg-[#141923] p-1 rounded-md border border-white/10">
            {(
              [
                { id: "preview", label: "Screen Preview", icon: Monitor },
                { id: "config", label: "Config Builder", icon: Sliders },
                { id: "build", label: "SDK & Build", icon: Package },
              ] as const
            ).map(({ id, label, icon: Icon }) => {
              const active = activeTab === id;
              return (
                <button
                  key={id}
                  type="button"
                  onClick={() => setActiveTab(id)}
                  className={`flex items-center gap-1.5 px-3 py-1.5 rounded text-xs font-medium transition-colors cursor-pointer ${
                    active
                      ? "bg-emerald-500/15 text-emerald-300 border border-emerald-500/30"
                      : "text-slate-400 hover:text-slate-200 border border-transparent"
                  }`}
                >
                  <Icon className="w-3.5 h-3.5" />
                  <span className="hidden sm:inline">{label}</span>
                </button>
              );
            })}
          </nav>

          {/* Right: Actions */}
          <div className="flex items-center gap-2 shrink-0">
            <button
              type="button"
              onClick={resetAll}
              className="hidden md:flex items-center gap-1.5 px-2.5 py-1.5 rounded border border-white/10 bg-[#141923] text-xs text-slate-300 hover:bg-white/5 cursor-pointer"
            >
              <RotateCcw className="w-3.5 h-3.5" />
              Reset
            </button>
            <button
              type="button"
              onClick={handleDownloadConfig}
              className="flex items-center gap-1.5 px-3 py-1.5 rounded bg-emerald-600 hover:bg-emerald-500 text-xs font-medium text-white cursor-pointer"
            >
              <Download className="w-3.5 h-3.5" />
              <span>Export config.json</span>
            </button>
          </div>
        </div>
      </header>

      {/* Main Content */}
      <main className="flex-1 max-w-7xl w-full mx-auto px-4 sm:px-6 py-6">
        {activeTab === "preview" && (
          <div className="grid grid-cols-1 lg:grid-cols-12 gap-6">
            {/* Left Rail: Screen & Font Workbench Controls */}
            <aside className="lg:col-span-4 space-y-5">
              {/* Master Switch */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] p-4 space-y-4">
                <div className="flex items-center justify-between">
                  <div>
                    <h2 className="text-sm font-semibold text-slate-100">Mod Rendering Switch</h2>
                    <p className="text-xs text-slate-400">
                      Simulates LeviLauncher ON/OFF state (boxes appear when OFF)
                    </p>
                  </div>
                  <button
                    type="button"
                    onClick={() =>
                      setConfig((prev) => ({ ...prev, enabled: !prev.enabled }))
                    }
                    className={`px-3 py-1 rounded text-xs font-mono font-semibold border cursor-pointer ${
                      config.enabled
                        ? "bg-emerald-500/20 border-emerald-500/40 text-emerald-300"
                        : "bg-rose-500/15 border-rose-500/40 text-rose-300"
                    }`}
                  >
                    {config.enabled ? "ON" : "OFF"}
                  </button>
                </div>

                {/* Screen Picker */}
                <div className="space-y-1.5">
                  <label className="text-xs font-medium text-slate-300 block">
                    Minecraft Bedrock Screen
                  </label>
                  <div className="grid grid-cols-1 gap-1.5">
                    {(Object.keys(SCREEN_SAMPLES) as ScreenKey[]).map((key) => {
                      const active = selectedScreen === key;
                      return (
                        <button
                          key={key}
                          type="button"
                          onClick={() => setSelectedScreen(key)}
                          className={`text-left px-3 py-2 rounded border text-xs flex items-center justify-between cursor-pointer ${
                            active
                              ? "bg-emerald-500/10 border-emerald-500/40 text-emerald-200 font-medium"
                              : "bg-[#0d1118] border-white/10 text-slate-300 hover:border-white/20"
                          }`}
                        >
                          <span>{SCREEN_SAMPLES[key].label}</span>
                          <span className="font-mono text-[11px] text-slate-400">
                            {handleScreenToggleCheck(key) ? "SHAPED" : "BYPASSED"}
                          </span>
                        </button>
                      );
                    })}
                  </div>
                </div>
              </section>

              {/* Font Loader (.ttf / .otf) */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] p-4 space-y-3">
                <div className="flex items-center justify-between">
                  <h2 className="text-sm font-semibold text-slate-100 flex items-center gap-2">
                    <Type className="w-4 h-4 text-emerald-400" />
                    Font Preview (.TTF / .OTF)
                  </h2>
                  <button
                    type="button"
                    onClick={() => fileInputRef.current?.click()}
                    className="flex items-center gap-1.5 px-2.5 py-1 rounded bg-[#1a2130] hover:bg-[#232d40] border border-white/15 text-xs text-slate-200 cursor-pointer"
                  >
                    <FolderOpen className="w-3.5 h-3.5" />
                    Load Font
                  </button>
                  <input
                    ref={fileInputRef}
                    type="file"
                    accept=".ttf,.otf"
                    onChange={handleFontUpload}
                    className="hidden"
                  />
                </div>

                {fontError && (
                  <p className="text-xs text-rose-300 bg-rose-500/10 border border-rose-500/30 rounded px-2.5 py-1.5">
                    {fontError}
                  </p>
                )}

                <div className="space-y-1.5">
                  <button
                    type="button"
                    onClick={() => {
                      setActivePreviewFontFamily("BundledNotoMyanmar");
                      setConfig((p) => ({
                        ...p,
                        defaultFont: "NotoSansMyanmar-Regular.ttf",
                      }));
                    }}
                    className={`w-full text-left px-3 py-2 rounded border text-xs flex items-center justify-between cursor-pointer ${
                      config.defaultFont === "NotoSansMyanmar-Regular.ttf"
                        ? "bg-emerald-500/10 border-emerald-500/40 text-emerald-200"
                        : "bg-[#0d1118] border-white/10 text-slate-300"
                    }`}
                  >
                    <span className="truncate font-mono">NotoSansMyanmar-Regular.ttf</span>
                    <span className="text-[11px] text-slate-400 shrink-0">Bundled</span>
                  </button>

                  {uploadedFonts.map((f) => (
                    <div
                      key={f.filename}
                      className={`px-3 py-2 rounded border text-xs flex items-center justify-between gap-2 ${
                        config.defaultFont === f.filename
                          ? "bg-emerald-500/10 border-emerald-500/40 text-emerald-200"
                          : "bg-[#0d1118] border-white/10 text-slate-300"
                      }`}
                    >
                      <button
                        type="button"
                        onClick={() => {
                          setActivePreviewFontFamily(f.family);
                          setConfig((p) => ({ ...p, defaultFont: f.filename }));
                        }}
                        className="truncate font-mono text-left flex-1 cursor-pointer"
                      >
                        {f.filename} ({Math.round(f.sizeBytes / 1024)} KB)
                      </button>
                      <button
                        type="button"
                        onClick={() => handleRemoveUploadedFont(f.filename)}
                        className="text-slate-400 hover:text-rose-300 cursor-pointer"
                        title="Remove font"
                      >
                        <Trash2 className="w-3.5 h-3.5" />
                      </button>
                    </div>
                  ))}
                </div>

                {/* Live Typography Sliders */}
                <div className="pt-2 border-t border-white/10 space-y-3">
                  <div>
                    <div className="flex justify-between text-xs mb-1">
                      <span className="text-slate-400">Font Size</span>
                      <span className="font-mono tabular-nums text-slate-200">
                        {config.fontSize.toFixed(0)} px
                      </span>
                    </div>
                    <input
                      type="range"
                      min={8}
                      max={48}
                      step={1}
                      value={config.fontSize}
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, fontSize: Number(e.target.value) }))
                      }
                      className="w-full accent-emerald-500"
                    />
                  </div>
                  <div>
                    <div className="flex justify-between text-xs mb-1">
                      <span className="text-slate-400">Text Scale</span>
                      <span className="font-mono tabular-nums text-slate-200">
                        {config.textScale.toFixed(2)}x
                      </span>
                    </div>
                    <input
                      type="range"
                      min={0.5}
                      max={2.5}
                      step={0.05}
                      value={config.textScale}
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, textScale: Number(e.target.value) }))
                      }
                      className="w-full accent-emerald-500"
                    />
                  </div>
                  <div>
                    <div className="flex justify-between text-xs mb-1">
                      <span className="text-slate-400">Line Spacing</span>
                      <span className="font-mono tabular-nums text-slate-200">
                        {config.lineSpacing.toFixed(2)}
                      </span>
                    </div>
                    <input
                      type="range"
                      min={0.8}
                      max={2.5}
                      step={0.05}
                      value={config.lineSpacing}
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, lineSpacing: Number(e.target.value) }))
                      }
                      className="w-full accent-emerald-500"
                    />
                  </div>
                  <label className="flex items-center justify-between text-xs text-slate-300 cursor-pointer">
                    <span>Minecraft Drop Shadow</span>
                    <input
                      type="checkbox"
                      checked={config.renderShadow}
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, renderShadow: e.target.checked }))
                      }
                      className="accent-emerald-500"
                    />
                  </label>
                </div>
              </section>
            </aside>

            {/* Right Main Viewport: Simulated Bedrock UI + IME Tester */}
            <div className="lg:col-span-8 space-y-5">
              {/* Screen Frame */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] overflow-hidden">
                <div className="px-4 py-3 border-b border-white/10 bg-[#161b26] flex items-center justify-between">
                  <div className="flex items-center gap-2">
                    <Layers className="w-4 h-4 text-emerald-400" />
                    <span className="text-sm font-semibold">
                      Bedrock UI Surface — {SCREEN_SAMPLES[selectedScreen].label}
                    </span>
                  </div>
                  <span className="text-xs font-mono text-slate-400">
                    Font: {config.defaultFont} · Effective {effectiveFontSize}px
                  </span>
                </div>

                {/* Bedrock Dark Slate Canvas */}
                <div className="p-5 bg-[#1b1f27] space-y-3 border-b border-white/10">
                  {SCREEN_SAMPLES[selectedScreen].lines.map((row, index) => (
                    <div
                      key={index}
                      className="rounded border border-black/60 bg-[#2a303b]/90 px-4 py-3 shadow-inner"
                    >
                      <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400 mb-1">
                        {row.role}
                      </div>
                      <RenderedMinecraftLine
                        text={row.text}
                        fontFamily={activePreviewFontFamily}
                        fontSize={effectiveFontSize}
                        lineSpacing={config.lineSpacing}
                        renderShadow={config.renderShadow}
                        enabled={activeScreenEnabled}
                      />
                    </div>
                  ))}
                </div>

                {/* Interactive Myanmar Input / Formatting Tester */}
                <div className="p-5 space-y-3">
                  <div className="flex items-center justify-between gap-2">
                    <label className="text-xs font-semibold text-slate-200 flex items-center gap-1.5">
                      <MessageSquare className="w-3.5 h-3.5 text-emerald-400" />
                      Interactive Unicode & Minecraft Color Code Tester
                    </label>
                    <div className="text-xs font-mono tabular-nums text-slate-400">
                      {myanmarCount} Myanmar scalars · {utf8Bytes} UTF-8 bytes
                    </div>
                  </div>

                  <textarea
                    rows={2}
                    value={sampleInput}
                    onChange={(e) => setSampleInput(e.target.value)}
                    placeholder="Type Myanmar Unicode text (e.g. မင်္ဂလာပါ, ကျွန်တော်, သင်္ကြန်) with optional § color codes..."
                    className="w-full rounded border border-white/15 bg-[#0b0e14] px-3 py-2 text-sm text-slate-100 focus:outline-none focus:border-emerald-500"
                  />

                  {zawgyiWarning && (
                    <div className="text-xs text-amber-300 bg-amber-500/10 border border-amber-500/30 rounded px-3 py-2">
                      Legacy Zawgyi-range codepoints detected. Native mod option{" "}
                      <code className="font-mono">zawgyiAutoConvert</code> converts Zawgyi runs
                      to canonical Myanmar Unicode before HarfBuzz shaping.
                    </div>
                  )}

                  <div className="rounded border border-black/60 bg-[#212630] px-4 py-3">
                    <div className="text-[11px] font-mono text-slate-400 mb-1">
                      Live OpenType Output ({activeScreenEnabled ? "HarfBuzz features active" : "Mod Disabled Fallback"})
                    </div>
                    <RenderedMinecraftLine
                      text={sampleInput}
                      fontFamily={activePreviewFontFamily}
                      fontSize={effectiveFontSize}
                      lineSpacing={config.lineSpacing}
                      renderShadow={config.renderShadow}
                      enabled={activeScreenEnabled}
                    />
                  </div>

                  <div className="flex flex-wrap gap-2 pt-1">
                    {[
                      "မင်္ဂလာပါ Minecraft Bedrock",
                      "§eကင်္သီ §aသင်္ကြန် §bကျွန်တော် §dပြည်ထောင်စု",
                      "§fစိန်ဓား §7(§bထက်မြက်မှု V§7) · ၁၂၃၄၅",
                    ].map((preset) => (
                      <button
                        key={preset}
                        type="button"
                        onClick={() => setSampleInput(preset)}
                        className="px-2.5 py-1 rounded border border-white/10 bg-[#171c26] hover:bg-[#1e2533] text-xs text-slate-300 cursor-pointer myanmar-opentype"
                      >
                        {preset.replace(/§./g, "")}
                      </button>
                    ))}
                  </div>
                </div>
              </section>
            </div>
          </div>
        )}

        {activeTab === "config" && (
          <div className="grid grid-cols-1 lg:grid-cols-12 gap-6">
            {/* Left: Form Controls mirroring ModSettings modules */}
            <div className="lg:col-span-7 space-y-5">
              {/* General */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] p-4 space-y-3">
                <h2 className="text-sm font-semibold text-slate-100 flex items-center gap-2">
                  <Settings className="w-4 h-4 text-emerald-400" />
                  1. General Settings (Myanmar Unicode: General)
                </h2>
                <div className="grid grid-cols-1 sm:grid-cols-2 gap-3 text-xs">
                  {(
                    [
                      ["enabled", "Master Mod Enabled"],
                      ["enableTextRendering", "Enable Myanmar Text Rendering"],
                      ["renderShadow", "Text Drop Shadow"],
                      ["zawgyiAutoConvert", "Zawgyi Auto-Convert"],
                    ] as const
                  ).map(([key, label]) => (
                    <label
                      key={key}
                      className="flex items-center justify-between px-3 py-2 rounded border border-white/10 bg-[#0d1118] cursor-pointer"
                    >
                      <span>{label}</span>
                      <input
                        type="checkbox"
                        checked={config[key]}
                        onChange={(e) =>
                          setConfig((p) => ({ ...p, [key]: e.target.checked }))
                        }
                        className="accent-emerald-500"
                      />
                    </label>
                  ))}
                </div>

                <div className="grid grid-cols-1 sm:grid-cols-2 gap-3 text-xs pt-1">
                  <label className="space-y-1">
                    <span className="text-slate-400 block">Default Font</span>
                    <select
                      value={config.defaultFont}
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, defaultFont: e.target.value }))
                      }
                      className="w-full rounded border border-white/15 bg-[#0d1118] px-2.5 py-2 font-mono text-slate-200"
                    >
                      {availableFontOptions.map((f) => (
                        <option key={f} value={f}>
                          {f}
                        </option>
                      ))}
                    </select>
                  </label>
                  <label className="space-y-1">
                    <span className="text-slate-400 block">Import Path on Android</span>
                    <input
                      type="text"
                      value={config.lastImportPath}
                      placeholder="/sdcard/Fonts/Pyidaungsu.ttf"
                      onChange={(e) =>
                        setConfig((p) => ({ ...p, lastImportPath: e.target.value }))
                      }
                      className="w-full rounded border border-white/15 bg-[#0d1118] px-2.5 py-2 font-mono text-slate-200"
                    />
                  </label>
                </div>
              </section>

              {/* Chat & Item */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] p-4 space-y-3">
                <h2 className="text-sm font-semibold text-slate-100">
                  2. Chat & Item Text Settings
                </h2>
                <div className="grid grid-cols-1 sm:grid-cols-2 gap-3 text-xs">
                  {(
                    [
                      ["enableChatRendering", "Enable Chat Rendering"],
                      ["enableChatInput", "Enable Chat Input (Android IME)"],
                      ["enableChatMessages", "Enable Chat Messages"],
                      ["enableChatPlayerNames", "Enable Chat Player Names"],
                      ["enableChatHistory", "Enable Chat History"],
                      ["enableItemRendering", "Enable Item Rendering"],
                      ["enableItemNames", "Enable Item Names"],
                      ["enableItemDescriptions", "Enable Item Descriptions"],
                      ["enableItemTooltips", "Enable Item Tooltips"],
                    ] as const
                  ).map(([key, label]) => (
                    <label
                      key={key}
                      className="flex items-center justify-between px-3 py-2 rounded border border-white/10 bg-[#0d1118] cursor-pointer"
                    >
                      <span>{label}</span>
                      <input
                        type="checkbox"
                        checked={config[key]}
                        onChange={(e) =>
                          setConfig((p) => ({ ...p, [key]: e.target.checked }))
                        }
                        className="accent-emerald-500"
                      />
                    </label>
                  ))}
                </div>
              </section>

              {/* All Screens & Advanced */}
              <section className="rounded-lg border border-white/10 bg-[#12161f] p-4 space-y-3">
                <h2 className="text-sm font-semibold text-slate-100">
                  3. All Screens & Engine Performance
                </h2>
                <div className="grid grid-cols-1 sm:grid-cols-2 gap-3 text-xs">
                  {(
                    [
                      ["enableOtherScreensRendering", "Master All-Screens Switch"],
                      ["enableMainMenuText", "Main Menu Text"],
                      ["enablePlayScreenText", "Play Screen Text"],
                      ["enableWorldScreenText", "World Screen Text"],
                      ["enableCreateWorldText", "Create World Text"],
                      ["enableEditWorldText", "Edit World Text"],
                      ["enableInventoryText", "Inventory Text"],
                      ["enableCraftingText", "Crafting Screen Text"],
                      ["enableGameSettingsText", "Game Settings Text"],
                      ["enableMarketplaceText", "Marketplace Text"],
                      ["enableDialogPopupText", "Dialog / Popup Text"],
                      ["enableOtherGameUiText", "Other Game UI Text"],
                      ["preferTessellatorBatching", "Tessellator Quad Batching"],
                      ["debugLogging", "Android Logcat Debug Logs"],
                    ] as const
                  ).map(([key, label]) => (
                    <label
                      key={key}
                      className="flex items-center justify-between px-3 py-2 rounded border border-white/10 bg-[#0d1118] cursor-pointer"
                    >
                      <span>{label}</span>
                      <input
                        type="checkbox"
                        checked={config[key]}
                        onChange={(e) =>
                          setConfig((p) => ({ ...p, [key]: e.target.checked }))
                        }
                        className="accent-emerald-500"
                      />
                    </label>
                  ))}
                </div>
              </section>
            </div>

            {/* Right: Live JSON */}
            <div className="lg:col-span-5">
              <section className="rounded-lg border border-white/10 bg-[#12161f] overflow-hidden sticky top-20">
                <div className="px-4 py-3 border-b border-white/10 bg-[#161b26] flex items-center justify-between">
                  <div className="flex items-center gap-2 text-xs font-mono text-slate-200">
                    <FileCode2 className="w-4 h-4 text-emerald-400" />
                    config/config.json (Schema v1)
                  </div>
                  <div className="flex items-center gap-2">
                    <button
                      type="button"
                      onClick={handleCopyJson}
                      className="flex items-center gap-1 px-2 py-1 rounded border border-white/10 bg-[#1e2432] text-xs text-slate-200 hover:bg-white/10 cursor-pointer"
                    >
                      {copiedJson ? <Check className="w-3.5 h-3.5 text-emerald-400" /> : <Copy className="w-3.5 h-3.5" />}
                      {copiedJson ? "Copied" : "Copy"}
                    </button>
                  </div>
                </div>
                <pre className="p-4 text-xs font-mono text-emerald-200/90 overflow-auto max-h-[70vh] leading-relaxed">
                  {jsonOutput}
                </pre>
              </section>
            </div>
          </div>
        )}

        {activeTab === "build" && (
          <div className="space-y-6">
            {/* Manifest & Package Summary */}
            <section className="rounded-lg border border-white/10 bg-[#12161f] p-5 space-y-4">
              <div className="flex flex-col sm:flex-row sm:items-center justify-between gap-3">
                <div>
                  <h2 className="text-base font-semibold text-slate-100">
                    LeviLauncher Native Package Specification
                  </h2>
                  <p className="text-xs text-slate-400">
                    Built via CMake 3.22+ · C++20 · FreeType 2.13.3 · HarfBuzz 10.2.0 · Preloader Android SDK 0.2.3
                  </p>
                </div>
                <span className="font-mono text-xs px-3 py-1.5 rounded bg-[#0d1118] border border-white/10 text-emerald-300">
                  myanmar_unicode-0.1.0-arm64-v8a.levipack
                </span>
              </div>

              <div className="grid grid-cols-1 md:grid-cols-3 gap-4 text-xs">
                <div className="rounded border border-white/10 bg-[#0d1118] p-3.5 space-y-1.5">
                  <div className="text-slate-400">Target Minecraft Bedrock</div>
                  <div className="font-mono text-slate-100">
                    {TARGET_VERSIONS.join(", ")}
                  </div>
                </div>
                <div className="rounded border border-white/10 bg-[#0d1118] p-3.5 space-y-1.5">
                  <div className="text-slate-400">Mod Type & Entrypoint</div>
                  <div className="font-mono text-slate-100">
                    preload-native · libmyanmar_unicode.so
                  </div>
                </div>
                <div className="rounded border border-white/10 bg-[#0d1118] p-3.5 space-y-1.5">
                  <div className="text-slate-400">Bundled Default Font</div>
                  <div className="font-mono text-slate-100">
                    NotoSansMyanmar-Regular.ttf (SIL OFL 1.1)
                  </div>
                </div>
              </div>
            </section>

            {/* Verification & Honest Scope Table */}
            <section className="rounded-lg border border-white/10 bg-[#12161f] overflow-hidden">
              <div className="px-5 py-3.5 border-b border-white/10 bg-[#161b26] flex items-center gap-2">
                <ShieldCheck className="w-4 h-4 text-emerald-400" />
                <h2 className="text-sm font-semibold text-slate-100">
                  Verification Status & Runtime Scope
                </h2>
              </div>
              <div className="overflow-x-auto">
                <table className="w-full text-left text-xs">
                  <thead className="border-b border-white/10 bg-[#0e1219] text-slate-400">
                    <tr>
                      <th className="py-2.5 px-4 font-medium">Component / Check</th>
                      <th className="py-2.5 px-4 font-medium">Environment</th>
                      <th className="py-2.5 px-4 font-medium">Status</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-white/10">
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        shaping_test (HarfBuzz Myanmar OpenType, kinzi, medials, Zawgyi)
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">Host Linux g++ C++20</td>
                      <td className="py-2.5 px-4 font-mono text-emerald-300">PASSED</td>
                    </tr>
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        font_test (SFNT validation, glyph rasterization, import/delete)
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">Host Linux g++ C++20</td>
                      <td className="py-2.5 px-4 font-mono text-emerald-300">PASSED</td>
                    </tr>
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        config_test & levi_config_generator
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">Host Linux g++ C++20</td>
                      <td className="py-2.5 px-4 font-mono text-emerald-300">PASSED</td>
                    </tr>
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        Android C++20 sources (-fsyntax-only -Wall -Wextra -Werror)
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">Host Linux + Preloader SDK 0.2.3</td>
                      <td className="py-2.5 px-4 font-mono text-emerald-300">PASSED (0 errors)</td>
                    </tr>
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        Android NDK arm64-v8a build (.levipack)
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">
                        GitHub Actions (.github/workflows/android-build.yml)
                      </td>
                      <td className="py-2.5 px-4 font-mono text-amber-300">
                        CI / NDK REQUIRED (not present in sandbox)
                      </td>
                    </tr>
                    <tr>
                      <td className="py-2.5 px-4 font-mono text-slate-200">
                        In-game rendering & hooks on Bedrock 1.26.60–1.26.66
                      </td>
                      <td className="py-2.5 px-4 text-slate-400">Android Device + LeviLauncher</td>
                      <td className="py-2.5 px-4 font-mono text-amber-300">
                        DEVICE VERIFICATION REQUIRED
                      </td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </section>
          </div>
        )}
      </main>
    </div>
  );
}
