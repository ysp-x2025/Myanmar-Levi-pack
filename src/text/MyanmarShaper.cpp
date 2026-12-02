#include "text/MyanmarShaper.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include <hb.h>

namespace myanmar_unicode {

namespace {

uint32_t packRgba(const RgbaColor &c) {
    const auto clampByte = [](float v) -> uint32_t {
        const float clamped = std::clamp(v, 0.0f, 1.0f);
        return static_cast<uint32_t>(std::lround(clamped * 255.0f));
    };
    return (clampByte(c.r) << 24U) | (clampByte(c.g) << 16U) |
           (clampByte(c.b) << 8U) | clampByte(c.a);
}

bool minecraftColorFromCode(char code, RgbaColor &outColor) {
    switch (code) {
        case '0': outColor = {0.0f, 0.0f, 0.0f, 1.0f}; return true;
        case '1': outColor = {0.0f, 0.0f, 0.667f, 1.0f}; return true;
        case '2': outColor = {0.0f, 0.667f, 0.0f, 1.0f}; return true;
        case '3': outColor = {0.0f, 0.667f, 0.667f, 1.0f}; return true;
        case '4': outColor = {0.667f, 0.0f, 0.0f, 1.0f}; return true;
        case '5': outColor = {0.667f, 0.0f, 0.667f, 1.0f}; return true;
        case '6': outColor = {1.0f, 0.667f, 0.0f, 1.0f}; return true;
        case '7': outColor = {0.667f, 0.667f, 0.667f, 1.0f}; return true;
        case '8': outColor = {0.333f, 0.333f, 0.333f, 1.0f}; return true;
        case '9': outColor = {0.333f, 0.333f, 1.0f, 1.0f}; return true;
        case 'a': case 'A': outColor = {0.333f, 1.0f, 0.333f, 1.0f}; return true;
        case 'b': case 'B': outColor = {0.333f, 1.0f, 1.0f, 1.0f}; return true;
        case 'c': case 'C': outColor = {1.0f, 0.333f, 0.333f, 1.0f}; return true;
        case 'd': case 'D': outColor = {1.0f, 0.333f, 1.0f, 1.0f}; return true;
        case 'e': case 'E': outColor = {1.0f, 1.0f, 0.333f, 1.0f}; return true;
        case 'f': case 'F': outColor = {1.0f, 1.0f, 1.0f, 1.0f}; return true;
        case 'g': case 'G': outColor = {0.867f, 0.839f, 0.02f, 1.0f}; return true;
        default: return false;
    }
}

void appendUtf8Cp(std::string &out, uint32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        appendUtf8Cp(out, 0xFFFD);
    }
}

bool isMyanmarConsonantOrIndependent(uint32_t cp) {
    return (cp >= 0x1000 && cp <= 0x102A) || cp == 0x103F ||
           (cp >= 0x104E && cp <= 0x104F) || (cp >= 0x1050 && cp <= 0x1055) ||
           (cp >= 0xAA60 && cp <= 0xAA76);
}

bool isMyanmarDigitOrPunct(uint32_t cp) {
    return (cp >= 0x1040 && cp <= 0x104D);
}

// Determines whether breaking before code point `cp` (given previous `prev`) would split a Myanmar syllable cluster.
bool canBreakBefore(uint32_t prev, uint32_t cp) {
    if (cp == ' ' || cp == '\t' || cp == '\n') return true;
    if (prev == ' ' || prev == '\t' || prev == '-' || prev == '/' || prev == 0x104A || prev == 0x104B) {
        return !MyanmarShaper::isMyanmarCombiningOrDependent(cp);
    }
    if (MyanmarShaper::isMyanmarCombiningOrDependent(cp)) {
        return false;
    }
    // Never break right after Virama (U+1039) because the next consonant stacks below it!
    if (prev == 0x1039) {
        return false;
    }
    // Never break right after Kinzi sequence (U+1004 U+103A U+1039)
    // Allow break between separate Myanmar syllables if line exceeds maxWidth
    if (isMyanmarConsonantOrIndependent(cp) && prev != 0x1031) {
        return true;
    }
    if (isMyanmarDigitOrPunct(cp) && !isMyanmarDigitOrPunct(prev)) {
        return true;
    }
    return false;
}

const std::array<hb_feature_t, 17> &myanmarFeatures() {
    static const std::array<hb_feature_t, 17> features = {
        hb_feature_t{HB_TAG('c', 'c', 'm', 'p'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('l', 'o', 'c', 'l'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('r', 'p', 'h', 'f'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('p', 'r', 'e', 'f'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('b', 'l', 'w', 'f'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('p', 's', 't', 'f'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('p', 'r', 'e', 's'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('a', 'b', 'v', 's'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('b', 'l', 'w', 's'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('p', 's', 't', 's'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('h', 'a', 'l', 'n'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('a', 'b', 'v', 'm'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('b', 'l', 'w', 'm'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('m', 'k', 'm', 'k'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('m', 'a', 'r', 'k'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('l', 'i', 'g', 'a'), 1, 0, static_cast<unsigned>(-1)},
        hb_feature_t{HB_TAG('k', 'e', 'r', 'n'), 1, 0, static_cast<unsigned>(-1)},
    };
    return features;
}

} // namespace

bool MyanmarShaper::isMyanmarCodePoint(uint32_t cp) noexcept {
    return (cp >= 0x1000 && cp <= 0x109F) ||
           (cp >= 0xAA60 && cp <= 0xAA7F) ||
           (cp >= 0xA9E0 && cp <= 0xA9FF);
}

bool MyanmarShaper::isMyanmarCombiningOrDependent(uint32_t cp) noexcept {
    return (cp >= 0x102B && cp <= 0x103E) ||
           (cp >= 0x1056 && cp <= 0x1059) ||
           (cp >= 0x105E && cp <= 0x1060) ||
           (cp >= 0x1062 && cp <= 0x1064) ||
           (cp >= 0x1067 && cp <= 0x106D) ||
           (cp >= 0x1071 && cp <= 0x1074) ||
           (cp >= 0x1082 && cp <= 0x108D) ||
           cp == 0x108F || cp == 0x109A || cp == 0x109B || cp == 0x109C ||
           cp == 0x109D || cp == 0x200C || cp == 0x200D;
}

bool MyanmarShaper::containsMyanmarOrExtended(std::string_view utf8) {
    const std::size_t n = utf8.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto b0 = static_cast<uint8_t>(utf8[i]);
        if (b0 < 0x80U) continue;
        // Myanmar block U+1000..U+109F starts with E1 80..82
        // Extended-A U+AA60..U+AA7F starts with EA A9
        // Extended-B U+A9E0..U+A9FF starts with EA A7
        if (b0 == 0xE1 && i + 2 < n) {
            const auto b1 = static_cast<uint8_t>(utf8[i + 1]);
            if (b1 >= 0x80 && b1 <= 0x82) return true;
        } else if (b0 == 0xEA && i + 2 < n) {
            const auto b1 = static_cast<uint8_t>(utf8[i + 1]);
            if (b1 == 0xA7 || b1 == 0xA9) return true;
        }
    }
    return false;
}

std::vector<uint32_t> MyanmarShaper::decodeUtf8Safe(std::string_view utf8) {
    std::vector<uint32_t> out;
    out.reserve(utf8.size());
    const std::size_t n = utf8.size();
    std::size_t i = 0;
    while (i < n) {
        const auto b0 = static_cast<uint8_t>(utf8[i]);
        if (b0 < 0x80U) {
            out.push_back(b0);
            ++i;
        } else if ((b0 & 0xE0U) == 0xC0U) {
            if (i + 1 < n) {
                const auto b1 = static_cast<uint8_t>(utf8[i + 1]);
                if ((b1 & 0xC0U) == 0x80U) {
                    const uint32_t cp = ((b0 & 0x1FU) << 6U) | (b1 & 0x3FU);
                    out.push_back(cp >= 0x80U ? cp : 0xFFFDU);
                    i += 2;
                    continue;
                }
            }
            out.push_back(0xFFFDU);
            ++i;
        } else if ((b0 & 0xF0U) == 0xE0U) {
            if (i + 2 < n) {
                const auto b1 = static_cast<uint8_t>(utf8[i + 1]);
                const auto b2 = static_cast<uint8_t>(utf8[i + 2]);
                if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
                    const uint32_t cp = ((b0 & 0x0FU) << 12U) | ((b1 & 0x3FU) << 6U) | (b2 & 0x3FU);
                    const bool valid = cp >= 0x800U && !(cp >= 0xD800U && cp <= 0xDFFFU);
                    out.push_back(valid ? cp : 0xFFFDU);
                    i += 3;
                    continue;
                }
            }
            out.push_back(0xFFFDU);
            ++i;
        } else if ((b0 & 0xF8U) == 0xF0U) {
            if (i + 3 < n) {
                const auto b1 = static_cast<uint8_t>(utf8[i + 1]);
                const auto b2 = static_cast<uint8_t>(utf8[i + 2]);
                const auto b3 = static_cast<uint8_t>(utf8[i + 3]);
                if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
                    const uint32_t cp = ((b0 & 0x07U) << 18U) | ((b1 & 0x3FU) << 12U) |
                                        ((b2 & 0x3FU) << 6U) | (b3 & 0x3FU);
                    out.push_back((cp >= 0x10000U && cp <= 0x10FFFFU) ? cp : 0xFFFDU);
                    i += 4;
                    continue;
                }
            }
            out.push_back(0xFFFDU);
            ++i;
        } else {
            out.push_back(0xFFFDU);
            ++i;
        }
    }
    return out;
}

std::string MyanmarShaper::encodeUtf8(const std::vector<uint32_t> &codePoints) {
    std::string out;
    out.reserve(codePoints.size() * 3U);
    for (uint32_t cp : codePoints) {
        appendUtf8Cp(out, cp);
    }
    return out;
}

bool MyanmarShaper::isLikelyZawgyi(std::string_view utf8) {
    const auto cps = decodeUtf8Safe(utf8);
    if (cps.empty()) return false;

    int zawgyiHints = 0;
    int unicodeHints = 0;

    for (std::size_t i = 0; i < cps.size(); ++i) {
        const uint32_t cp = cps[i];
        // Exclusive Zawgyi code points (used in Unicode only for minority languages)
        if ((cp >= 0x1060 && cp <= 0x1097 && cp != 0x1090) || cp == 0x105A || cp == 0x104E) {
            // 105A in Zawgyi is tall-aa + asat? Actually 105A is Mon Nya; 1060..108F are Zawgyi ligatures
            if (cp >= 0x1060 && cp <= 0x108F) zawgyiHints += 3;
        }
        if (cp == 0x1033 || cp == 0x1034 || cp == 0x103B || cp == 0x103C || cp == 0x103D) {
            if (cp == 0x1033 || cp == 0x1034) zawgyiHints += 2; // Zawgyi u/uu
        }
        // Leading U+1031 before consonant is strong Zawgyi signal
        if (cp == 0x1031 && i + 1 < cps.size() &&
            ((cps[i + 1] >= 0x1000 && cps[i + 1] <= 0x1021) ||
             (cps[i + 1] >= 0x103B && cps[i + 1] <= 0x103E) ||
             (cps[i + 1] >= 0x107E && cps[i + 1] <= 0x1084))) {
            zawgyiHints += 4;
        }
        // Leading Medial Ra (103B/107E..1084) before consonant is Zawgyi
        if ((cp == 0x103C || (cp >= 0x107E && cp <= 0x1084)) && i + 1 < cps.size() &&
            cps[i + 1] >= 0x1000 && cps[i + 1] <= 0x1021) {
            zawgyiHints += 4;
        }
        // Unicode Virama 1039 followed by consonant or Unicode medial 103B..103E after consonant
        if (cp == 0x1039 && i + 1 < cps.size() && cps[i + 1] >= 0x1000 && cps[i + 1] <= 0x1021) {
            unicodeHints += 4;
        }
        if (cp == 0x103A && i > 0 && cps[i - 1] >= 0x1000 && cps[i - 1] <= 0x1021) {
            unicodeHints += 2;
        }
        if ((cp == 0x102F || cp == 0x1030) && i > 0 &&
            (isMyanmarConsonantOrIndependent(cps[i - 1]) ||
             (cps[i - 1] >= 0x103B && cps[i - 1] <= 0x103E))) {
            unicodeHints += 2;
        }
    }
    return zawgyiHints > 0 && zawgyiHints > unicodeHints;
}

std::string MyanmarShaper::convertZawgyiToUnicode(std::string_view utf8) {
    if (!isLikelyZawgyi(utf8)) {
        return std::string(utf8);
    }

    const auto in = decodeUtf8Safe(utf8);
    std::vector<uint32_t> expanded;
    expanded.reserve(in.size() * 2U);

    // Step 1: Expand Zawgyi presentation code points into Unicode sequences
    for (uint32_t cp : in) {
        switch (cp) {
            case 0x1033: expanded.push_back(0x102F); break; // -u
            case 0x1034: expanded.push_back(0x1030); break; // -uu
            case 0x103A: expanded.push_back(0x103B); break; // Zawgyi medial ya -> Unicode 103B
            case 0x103B: expanded.push_back(0x103C); break; // Zawgyi medial ra -> Unicode 103C
            case 0x103C: expanded.push_back(0x103D); break; // Zawgyi medial wa -> Unicode 103D
            case 0x103D: expanded.push_back(0x103E); break; // Zawgyi medial ha -> Unicode 103E
            case 0x1039: expanded.push_back(0x103A); break; // Zawgyi asat -> Unicode 103A
            case 0x105A: expanded.push_back(0x102B); expanded.push_back(0x103A); break;
            case 0x1060: expanded.push_back(0x1039); expanded.push_back(0x1000); break;
            case 0x1061: expanded.push_back(0x1039); expanded.push_back(0x1001); break;
            case 0x1062: expanded.push_back(0x1039); expanded.push_back(0x1002); break;
            case 0x1063: expanded.push_back(0x1039); expanded.push_back(0x1003); break;
            case 0x1064: // Kinzi in Zawgyi
                expanded.push_back(0x1004);
                expanded.push_back(0x103A);
                expanded.push_back(0x1039);
                break;
            case 0x1065: expanded.push_back(0x1039); expanded.push_back(0x1005); break;
            case 0x1066: case 0x1067: expanded.push_back(0x1039); expanded.push_back(0x1006); break;
            case 0x1068: expanded.push_back(0x1039); expanded.push_back(0x1007); break;
            case 0x1069: expanded.push_back(0x1039); expanded.push_back(0x1008); break;
            case 0x106A: expanded.push_back(0x1009); break;
            case 0x106B: expanded.push_back(0x100A); break;
            case 0x106C: expanded.push_back(0x1039); expanded.push_back(0x100B); break;
            case 0x106D: expanded.push_back(0x1039); expanded.push_back(0x100C); break;
            case 0x106E: expanded.push_back(0x100D); expanded.push_back(0x1039); expanded.push_back(0x100D); break;
            case 0x106F: expanded.push_back(0x100E); expanded.push_back(0x1039); expanded.push_back(0x100D); break;
            case 0x1070: expanded.push_back(0x1039); expanded.push_back(0x100F); break;
            case 0x1071: case 0x1072: expanded.push_back(0x1039); expanded.push_back(0x1010); break;
            case 0x1073: case 0x1074: expanded.push_back(0x1039); expanded.push_back(0x1011); break;
            case 0x1075: expanded.push_back(0x1039); expanded.push_back(0x1012); break;
            case 0x1076: expanded.push_back(0x1039); expanded.push_back(0x1013); break;
            case 0x1077: expanded.push_back(0x1039); expanded.push_back(0x1014); break;
            case 0x1078: expanded.push_back(0x1039); expanded.push_back(0x1015); break;
            case 0x1079: expanded.push_back(0x1039); expanded.push_back(0x1016); break;
            case 0x107A: expanded.push_back(0x1039); expanded.push_back(0x1017); break;
            case 0x107B: expanded.push_back(0x1039); expanded.push_back(0x1018); break;
            case 0x107C: expanded.push_back(0x1039); expanded.push_back(0x1019); break;
            case 0x107D: expanded.push_back(0x103B); break;
            case 0x107E: case 0x107F: case 0x1080: case 0x1081:
            case 0x1082: case 0x1083: case 0x1084:
                expanded.push_back(0x103C);
                break;
            case 0x1085: expanded.push_back(0x1039); expanded.push_back(0x101C); break;
            case 0x1086: expanded.push_back(0x103F); break;
            case 0x1087: expanded.push_back(0x103E); break;
            case 0x1088: expanded.push_back(0x103E); expanded.push_back(0x102F); break;
            case 0x1089: expanded.push_back(0x103E); expanded.push_back(0x1030); break;
            case 0x108A: expanded.push_back(0x103D); expanded.push_back(0x103E); break;
            case 0x108B: expanded.push_back(0x1004); expanded.push_back(0x103A); expanded.push_back(0x1039); expanded.push_back(0x102D); break;
            case 0x108C: expanded.push_back(0x1004); expanded.push_back(0x103A); expanded.push_back(0x1039); expanded.push_back(0x102E); break;
            case 0x108D: expanded.push_back(0x1004); expanded.push_back(0x103A); expanded.push_back(0x1039); expanded.push_back(0x1036); break;
            case 0x108E: expanded.push_back(0x102D); expanded.push_back(0x1036); break;
            case 0x1094: case 0x1095: expanded.push_back(0x1037); break;
            default: expanded.push_back(cp); break;
        }
    }

    // Step 2: Reorder visual pre-base Vowel E (1031) and Medial Ra (103C) after base consonant (+ stacked consonant)
    std::vector<uint32_t> reordered;
    reordered.reserve(expanded.size());
    for (std::size_t i = 0; i < expanded.size(); ++i) {
        if (expanded[i] == 0x1031 || expanded[i] == 0x103C) {
            std::vector<uint32_t> preBase;
            while (i < expanded.size() && (expanded[i] == 0x1031 || expanded[i] == 0x103C)) {
                preBase.push_back(expanded[i]);
                ++i;
            }
            if (i < expanded.size() && expanded[i] >= 0x1000 && expanded[i] <= 0x1021) {
                reordered.push_back(expanded[i]);
                // Keep stacked virama + consonant attached to base before medials/vowels
                if (i + 2 < expanded.size() && expanded[i + 1] == 0x1039) {
                    reordered.push_back(expanded[i + 1]);
                    reordered.push_back(expanded[i + 2]);
                    i += 2;
                }
                // Emit 103C (medial ra) before 1031 (vowel E) in canonical Unicode order
                for (uint32_t pb : preBase) {
                    if (pb == 0x103C) reordered.push_back(pb);
                }
                for (uint32_t pb : preBase) {
                    if (pb == 0x1031) reordered.push_back(pb);
                }
            } else {
                for (uint32_t pb : preBase) reordered.push_back(pb);
                if (i < expanded.size()) reordered.push_back(expanded[i]);
            }
        } else {
            reordered.push_back(expanded[i]);
        }
    }

    return encodeUtf8(reordered);
}

std::vector<FormatSegment> MyanmarShaper::parseMinecraftFormatting(std::string_view utf8,
                                                                   const RgbaColor &baseColor,
                                                                   bool stripColorSymbols) {
    std::vector<FormatSegment> segments;
    FormatSegment current;
    current.color = baseColor;

    const std::size_t n = utf8.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto b0 = static_cast<uint8_t>(utf8[i]);
        // UTF-8 for U+00A7 '§' is 0xC2 0xA7
        if (stripColorSymbols && b0 == 0xC2U && i + 1 < n &&
            static_cast<uint8_t>(utf8[i + 1]) == 0xA7U && i + 2 < n) {
            const char code = utf8[i + 2];
            if (!current.text.empty()) {
                segments.push_back(std::move(current));
                current.text.clear();
            }
            RgbaColor parsedColor;
            if (minecraftColorFromCode(code, parsedColor)) {
                parsedColor.a = baseColor.a;
                current.color = parsedColor;
                current.hasExplicitColor = true;
                current.bold = false;
                current.italic = false;
            } else if (code == 'l' || code == 'L') {
                current.bold = true;
            } else if (code == 'o' || code == 'O') {
                current.italic = true;
            } else if (code == 'r' || code == 'R') {
                current.color = baseColor;
                current.hasExplicitColor = false;
                current.bold = false;
                current.italic = false;
            }
            i += 2;
            continue;
        }
        current.text.push_back(utf8[i]);
    }
    if (!current.text.empty()) {
        segments.push_back(std::move(current));
    }
    return segments;
}

void MyanmarShaper::shapeSingleRun(const ShapeRun &run,
                                   const std::shared_ptr<LoadedFont> &primaryFont,
                                   const std::shared_ptr<LoadedFont> &fallbackFont,
                                   float pixelSize,
                                   std::vector<ShapedGlyph> &outGlyphs,
                                   float &outWidth,
                                   bool &outUsedFallback) {
    if (run.codePoints.empty() || !primaryFont || !primaryFont->isValid()) return;

    auto shapeWithFont = [&](const std::shared_ptr<LoadedFont> &font,
                             const std::vector<uint32_t> &cps,
                             std::vector<ShapedGlyph> &dest,
                             float &widthAcc,
                             bool &hasNotdef) {
        hasNotdef = false;
        hb_font_t *hbFont = font->hbFont();
        if (!hbFont) return;

        // Scale hb_font to 26.6 fractional pixels at `pixelSize`
        const int scale = static_cast<int>(std::lround(pixelSize * 64.0f));
        hb_font_set_scale(hbFont, scale, scale);

        hb_buffer_t *buf = hb_buffer_create();
        hb_buffer_set_direction(buf, HB_DIRECTION_LTR);
        if (run.isMyanmar) {
            hb_buffer_set_script(buf, HB_SCRIPT_MYANMAR);
            hb_buffer_set_language(buf, hb_language_from_string("my", -1));
        } else {
            hb_buffer_set_script(buf, HB_SCRIPT_LATIN);
            hb_buffer_set_language(buf, hb_language_from_string("en", -1));
        }
        hb_buffer_set_cluster_level(buf, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_CHARACTERS);
        hb_buffer_add_utf32(buf, cps.data(), static_cast<int>(cps.size()), 0, static_cast<int>(cps.size()));

        const auto &feats = myanmarFeatures();
        hb_shape(hbFont, buf, feats.data(), static_cast<unsigned int>(feats.size()));

        unsigned int glyphCount = 0;
        const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &glyphCount);
        const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(buf, &glyphCount);

        dest.reserve(dest.size() + glyphCount);
        for (unsigned int i = 0; i < glyphCount; ++i) {
            if (infos[i].codepoint == 0) {
                hasNotdef = true;
            }
            const float xa = static_cast<float>(pos[i].x_advance) / 64.0f;
            const float ya = static_cast<float>(pos[i].y_advance) / 64.0f;
            const float xo = static_cast<float>(pos[i].x_offset) / 64.0f;
            const float yo = static_cast<float>(pos[i].y_offset) / 64.0f;

            dest.push_back(ShapedGlyph{
                .glyphId = infos[i].codepoint,
                .cluster = infos[i].cluster,
                .xAdvance = xa,
                .yAdvance = ya,
                .xOffset = xo,
                .yOffset = yo,
                .color = run.color,
                .bold = run.bold,
                .italic = run.italic,
                .font = font,
            });
            widthAcc += xa;
        }
        hb_buffer_destroy(buf);
    };

    std::vector<ShapedGlyph> shaped;
    float runWidth = 0.0f;
    bool hasNotdef = false;
    shapeWithFont(primaryFont, run.codePoints, shaped, runWidth, hasNotdef);

    if (hasNotdef && fallbackFont && fallbackFont != primaryFont && fallbackFont->isValid()) {
        std::vector<ShapedGlyph> fallbackShaped;
        float fallbackWidth = 0.0f;
        bool fallbackNotdef = false;
        shapeWithFont(fallbackFont, run.codePoints, fallbackShaped, fallbackWidth, fallbackNotdef);
        if (!fallbackShaped.empty() && (!fallbackNotdef || shaped.empty())) {
            outGlyphs.insert(outGlyphs.end(),
                             std::make_move_iterator(fallbackShaped.begin()),
                             std::make_move_iterator(fallbackShaped.end()));
            outWidth += fallbackWidth;
            outUsedFallback = true;
            return;
        }
    }

    outGlyphs.insert(outGlyphs.end(),
                     std::make_move_iterator(shaped.begin()),
                     std::make_move_iterator(shaped.end()));
    outWidth += runWidth;
}

float MyanmarShaper::measureLineWidth(std::string_view utf8,
                                      const std::shared_ptr<LoadedFont> &primaryFont,
                                      const std::shared_ptr<LoadedFont> &fallbackFont,
                                      float pixelSize,
                                      bool zawgyiAutoConvert,
                                      bool showColorSymbol) {
    auto block = shapeText(utf8, primaryFont, fallbackFont, pixelSize,
                           0.0f, 1.0f, RgbaColor{}, zawgyiAutoConvert, showColorSymbol);
    return block ? block->maxWidth : 0.0f;
}

std::shared_ptr<const ShapedTextBlock> MyanmarShaper::shapeText(std::string_view utf8,
                                                                const std::shared_ptr<LoadedFont> &primaryFont,
                                                                const std::shared_ptr<LoadedFont> &fallbackFont,
                                                                float pixelSize,
                                                                float maxLineWidth,
                                                                float lineSpacingMultiplier,
                                                                const RgbaColor &baseColor,
                                                                bool zawgyiAutoConvert,
                                                                bool showColorSymbol,
                                                                std::size_t maxCacheEntries) {
    const float clampedSize = std::clamp(pixelSize, 6.0f, 96.0f);
    const float clampedSpacing = std::clamp(lineSpacingMultiplier, 0.8f, 2.5f);
    const float clampedMaxW = std::max(0.0f, maxLineWidth);

    const std::string primaryId = primaryFont ? primaryFont->metadata().id : "";
    const std::string fallbackId = fallbackFont ? fallbackFont->metadata().id : "";

    const CacheKey key{
        .text = std::string(utf8),
        .primaryFontId = primaryId,
        .fallbackFontId = fallbackId,
        .sizeTenths = static_cast<uint32_t>(std::lround(clampedSize * 10.0f)),
        .maxWidthTenths = static_cast<uint32_t>(std::lround(clampedMaxW * 10.0f)),
        .lineSpacingTenths = static_cast<uint32_t>(std::lround(clampedSpacing * 100.0f)),
        .packedColor = packRgba(baseColor),
        .zawgyiAutoConvert = zawgyiAutoConvert,
        .showColorSymbol = showColorSymbol,
    };

    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        if (auto it = mCache.find(key); it != mCache.end()) {
            return it->second;
        }
    }

    auto block = std::make_shared<ShapedTextBlock>();
    const auto activePrimary = (primaryFont && primaryFont->isValid()) ? primaryFont : fallbackFont;
    if (!activePrimary || !activePrimary->isValid()) {
        return block;
    }

    std::string normalized = zawgyiAutoConvert ? convertZawgyiToUnicode(utf8) : std::string(utf8);
    const auto formattedSegments = parseMinecraftFormatting(normalized, baseColor, !showColorSymbol);

    const float baseAscender = activePrimary->ascender(clampedSize);
    const float baseDescender = activePrimary->descender(clampedSize);
    const float rawHeight = activePrimary->lineHeight(clampedSize);
    block->lineHeight = std::max(clampedSize, rawHeight) * clampedSpacing;

    // Split into explicit newline-separated paragraphs first
    struct ParagraphSegment {
        std::vector<uint32_t> codePoints;
        RgbaColor color;
        bool bold;
        bool italic;
    };
    std::vector<std::vector<ParagraphSegment>> paragraphs(1);
    for (const auto &seg : formattedSegments) {
        const auto cps = decodeUtf8Safe(seg.text);
        std::vector<uint32_t> chunk;
        for (uint32_t cp : cps) {
            if (cp == '\r') continue;
            if (cp == '\n') {
                if (!chunk.empty()) {
                    paragraphs.back().push_back({std::move(chunk), seg.color, seg.bold, seg.italic});
                    chunk.clear();
                }
                paragraphs.emplace_back();
            } else {
                chunk.push_back(cp);
            }
        }
        if (!chunk.empty()) {
            paragraphs.back().push_back({std::move(chunk), seg.color, seg.bold, seg.italic});
        }
    }

    auto shapeParagraph = [&](const std::vector<ParagraphSegment> &para) -> ShapedLine {
        ShapedLine line;
        line.ascender = baseAscender;
        line.descender = baseDescender;
        for (const auto &seg : para) {
            // Segment into Myanmar vs non-Myanmar script runs
            std::size_t i = 0;
            while (i < seg.codePoints.size()) {
                const bool myanmarRun = isMyanmarCodePoint(seg.codePoints[i]);
                std::size_t j = i + 1;
                while (j < seg.codePoints.size()) {
                    const bool nextMy = isMyanmarCodePoint(seg.codePoints[j]);
                    if (nextMy != myanmarRun && seg.codePoints[j] != 0x200C && seg.codePoints[j] != 0x200D) {
                        break;
                    }
                    ++j;
                }
                ShapeRun run;
                run.codePoints.assign(seg.codePoints.begin() + static_cast<std::ptrdiff_t>(i),
                                      seg.codePoints.begin() + static_cast<std::ptrdiff_t>(j));
                run.isMyanmar = myanmarRun;
                run.color = seg.color;
                run.bold = seg.bold;
                run.italic = seg.italic;
                shapeSingleRun(run, activePrimary, fallbackFont, clampedSize,
                               line.glyphs, line.width, block->usedFallbackFont);
                i = j;
            }
        }
        return line;
    };

    for (const auto &para : paragraphs) {
        if (clampedMaxW <= 0.0f) {
            auto shapedLine = shapeParagraph(para);
            block->maxWidth = std::max(block->maxWidth, shapedLine.width);
            block->lines.push_back(std::move(shapedLine));
            continue;
        }

        // Flatten code points with per-cp style so wrapping preserves syllable boundaries & colors
        struct StyledCp {
            uint32_t cp;
            RgbaColor color;
            bool bold;
            bool italic;
        };
        std::vector<StyledCp> flat;
        for (const auto &seg : para) {
            for (uint32_t cp : seg.codePoints) {
                flat.push_back({cp, seg.color, seg.bold, seg.italic});
            }
        }

        if (flat.empty()) {
            block->lines.push_back(ShapedLine{{}, 0.0f, baseAscender, baseDescender});
            continue;
        }

        auto buildParaFromSlice = [&](std::size_t start, std::size_t end) {
            std::vector<ParagraphSegment> slice;
            for (std::size_t k = start; k < end; ++k) {
                if (slice.empty() ||
                    packRgba(slice.back().color) != packRgba(flat[k].color) ||
                    slice.back().bold != flat[k].bold ||
                    slice.back().italic != flat[k].italic) {
                    slice.push_back({{flat[k].cp}, flat[k].color, flat[k].bold, flat[k].italic});
                } else {
                    slice.back().codePoints.push_back(flat[k].cp);
                }
            }
            return shapeParagraph(slice);
        };

        std::size_t lineStart = 0;
        while (lineStart < flat.size()) {
            // Check if whole remaining slice fits
            auto fullLine = buildParaFromSlice(lineStart, flat.size());
            if (fullLine.width <= clampedMaxW || flat.size() - lineStart <= 1) {
                block->maxWidth = std::max(block->maxWidth, fullLine.width);
                block->lines.push_back(std::move(fullLine));
                break;
            }

            // Binary-like / syllable-boundary search for longest fitting prefix
            std::size_t bestBreak = lineStart + 1;
            std::size_t lastSafeBoundary = lineStart + 1;
            for (std::size_t end = lineStart + 1; end <= flat.size(); ++end) {
                const bool boundary = (end == flat.size()) ||
                                      canBreakBefore(flat[end - 1].cp, flat[end].cp);
                if (!boundary) continue;
                auto candidate = buildParaFromSlice(lineStart, end);
                if (candidate.width <= clampedMaxW) {
                    bestBreak = end;
                    lastSafeBoundary = end;
                } else {
                    if (bestBreak == lineStart + 1 && lastSafeBoundary > lineStart + 1) {
                        bestBreak = lastSafeBoundary;
                    }
                    break;
                }
            }

            // Ensure progress past combining marks if a single giant cluster exceeds maxWidth
            while (bestBreak < flat.size() &&
                   isMyanmarCombiningOrDependent(flat[bestBreak].cp)) {
                ++bestBreak;
            }

            auto line = buildParaFromSlice(lineStart, bestBreak);
            block->maxWidth = std::max(block->maxWidth, line.width);
            block->lines.push_back(std::move(line));

            lineStart = bestBreak;
            while (lineStart < flat.size() && flat[lineStart].cp == ' ') {
                ++lineStart;
            }
        }
    }

    block->totalHeight = block->lines.empty()
                             ? block->lineHeight
                             : static_cast<float>(block->lines.size()) * block->lineHeight;

    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        const std::size_t limit = std::max<std::size_t>(64, maxCacheEntries);
        if (mCache.size() >= limit && !mFifoOrder.empty()) {
            const auto evict = mFifoOrder.front();
            mFifoOrder.erase(mFifoOrder.begin());
            mCache.erase(evict);
        }
        mFifoOrder.push_back(key);
        mCache.emplace(key, block);
    }
    return block;
}

void MyanmarShaper::clearCache() {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    mCache.clear();
    mFifoOrder.clear();
}

} // namespace myanmar_unicode
