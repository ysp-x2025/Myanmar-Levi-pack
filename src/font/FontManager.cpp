#include "font/FontManager.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace myanmar_unicode {

namespace {
bool hasFontExtension(const std::filesystem::path &p) {
    std::string ext = p.extension().string();
    for (char &c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext == ".ttf" || ext == ".otf";
}

void scanDirectoryForFonts(const std::filesystem::path &dir,
                           int depth,
                           std::vector<ExternalFontCandidate> &out) {
    if (depth < 0) return;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return;
    }

    for (const auto &entry : std::filesystem::directory_iterator(
             dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ec) break;
        std::error_code entryEc;
        if (entry.is_regular_file(entryEc) && hasFontExtension(entry.path())) {
            const auto sz = entry.file_size(entryEc);
            if (!entryEc && sz >= 64) {
                out.push_back(ExternalFontCandidate{
                    .fileName = entry.path().filename().string(),
                    .fullPath = entry.path(),
                    .fileSize = static_cast<uint64_t>(sz),
                });
            }
        } else if (depth > 0 && entry.is_directory(entryEc)) {
            scanDirectoryForFonts(entry.path(), depth - 1, out);
        }
    }
}
} // namespace

bool FontManager::initialize(const std::filesystem::path &resourceDir,
                            const std::filesystem::path &dataDir,
                            const ModConfig &config,
                            std::string *outError) {
    std::lock_guard<std::mutex> lock(mMutex);
    mResourceDir = resourceDir;
    mDataDir = dataDir;
    mUserFontsDir = dataDir / "fonts";
    mLastError.clear();

    std::error_code ec;
    std::filesystem::create_directories(mUserFontsDir, ec);
    if (ec) {
        mLastError = "Failed to create fonts directory: " + ec.message();
        if (outError) *outError = mLastError;
        return false;
    }

    std::filesystem::create_directories(mDataDir / "import", ec);

    std::string loaderErr;
    if (!mLoader.init(&loaderErr)) {
        mLastError = loaderErr;
        if (outError) *outError = mLastError;
        return false;
    }

    const auto bundledNoto = defaultFontPath();
    std::string fallbackErr;
    mFallbackFont = loadFontInternal(bundledNoto, std::string(kDefaultFontFilename), true, &fallbackErr);
    if (!mFallbackFont) {
        mLastError = "Failed to load bundled NotoSansMyanmar-Regular.ttf: " + fallbackErr;
        if (outError) *outError = mLastError;
        return false;
    }

    mFonts.clear();
    mFonts.emplace(std::string(kDefaultFontFilename), mFallbackFont);

    // Load any .ttf/.otf already in <dataDir>/fonts/ as well as explicitly tracked config entries
    std::vector<std::string> candidateNames = config.importedFonts;
    if (std::filesystem::exists(mUserFontsDir, ec)) {
        for (const auto &entry : std::filesystem::directory_iterator(
                 mUserFontsDir, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) break;
            if (entry.is_regular_file(ec) && hasFontExtension(entry.path())) {
                const auto name = entry.path().filename().string();
                if (name != kDefaultFontFilename &&
                    std::find(candidateNames.begin(), candidateNames.end(), name) == candidateNames.end()) {
                    candidateNames.push_back(name);
                }
            }
        }
    }

    for (const auto &name : candidateNames) {
        if (name.empty() || name == kDefaultFontFilename) continue;
        const auto fontPath = mUserFontsDir / name;
        if (!std::filesystem::exists(fontPath, ec)) continue;
        std::string loadErr;
        auto font = loadFontInternal(fontPath, name, false, &loadErr);
        if (font) {
            mFonts[name] = std::move(font);
        } else if (mLastError.empty()) {
            mLastError = "Skipped invalid font '" + name + "': " + loadErr;
        }
    }

    return true;
}

void FontManager::shutdown() {
    std::lock_guard<std::mutex> lock(mMutex);
    mFonts.clear();
    mFallbackFont.reset();
}

std::shared_ptr<LoadedFont> FontManager::loadFontInternal(const std::filesystem::path &path,
                                                          const std::string &id,
                                                          bool isFallback,
                                                          std::string *outError) {
    return mLoader.loadFromFile(path, id, isFallback, outError);
}

bool FontManager::importFont(const std::filesystem::path &sourcePath,
                            std::string &outImportedFileName,
                            std::string &outError) {
    outImportedFileName.clear();
    outError.clear();

    if (!FontLoader::validateFontFileHeader(sourcePath, &outError)) {
        std::lock_guard<std::mutex> lock(mMutex);
        mLastError = outError;
        return false;
    }

    std::string fileName = sourcePath.filename().string();
    if (fileName.empty() || fileName == kDefaultFontFilename) {
        fileName = "imported_" + fileName;
    }

    std::lock_guard<std::mutex> lock(mMutex);
    std::error_code ec;
    std::filesystem::create_directories(mUserFontsDir, ec);
    if (ec) {
        outError = "Cannot create mod fonts directory: " + ec.message();
        mLastError = outError;
        return false;
    }

    const auto destPath = mUserFontsDir / fileName;
    if (std::filesystem::exists(destPath, ec) &&
        std::filesystem::equivalent(sourcePath, destPath, ec)) {
        // Already in place
    } else {
        std::filesystem::copy_file(sourcePath, destPath, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            outError = "Failed to copy font into mod storage: " + ec.message();
            mLastError = outError;
            return false;
        }
    }

    auto loaded = loadFontInternal(destPath, fileName, false, &outError);
    if (!loaded) {
        std::filesystem::remove(destPath, ec);
        mLastError = outError;
        return false;
    }

    mFonts[fileName] = std::move(loaded);
    outImportedFileName = fileName;
    mLastError.clear();
    return true;
}

bool FontManager::deleteFont(const std::string &fileName, std::string &outError) {
    outError.clear();
    if (fileName.empty() || fileName == kDefaultFontFilename) {
        outError = "Default NotoSansMyanmar-Regular.ttf font cannot be deleted";
        return false;
    }

    std::lock_guard<std::mutex> lock(mMutex);
    auto it = mFonts.find(fileName);
    if (it != mFonts.end()) {
        mFonts.erase(it);
    }

    std::error_code ec;
    const auto targetPath = mUserFontsDir / fileName;
    if (std::filesystem::exists(targetPath, ec)) {
        if (!std::filesystem::remove(targetPath, ec)) {
            outError = "Failed to remove font file: " + ec.message();
            mLastError = outError;
            return false;
        }
    }
    return true;
}

void FontManager::reloadUserFonts(const std::vector<std::string> &importedList) {
    std::lock_guard<std::mutex> lock(mMutex);
    for (auto it = mFonts.begin(); it != mFonts.end();) {
        if (it->first != kDefaultFontFilename) {
            it = mFonts.erase(it);
        } else {
            ++it;
        }
    }

    std::error_code ec;
    for (const auto &name : importedList) {
        if (name.empty() || name == kDefaultFontFilename) continue;
        const auto p = mUserFontsDir / name;
        if (!std::filesystem::exists(p, ec)) continue;
        std::string err;
        auto font = loadFontInternal(p, name, false, &err);
        if (font) {
            mFonts[name] = std::move(font);
        }
    }
}

void FontManager::clearAllGlyphCaches() {
    std::lock_guard<std::mutex> lock(mMutex);
    for (auto &[id, font] : mFonts) {
        if (font) font->clearGlyphCache();
    }
}

std::shared_ptr<LoadedFont> FontManager::defaultFallbackFont() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mFallbackFont;
}

std::shared_ptr<LoadedFont> FontManager::getFontOrDefault(const std::string &requestedName) const {
    std::lock_guard<std::mutex> lock(mMutex);
    if (!requestedName.empty()) {
        if (auto it = mFonts.find(requestedName); it != mFonts.end() && it->second && it->second->isValid()) {
            return it->second;
        }
    }
    return mFallbackFont;
}

std::vector<FontMetadata> FontManager::listInstalledFonts() const {
    std::lock_guard<std::mutex> lock(mMutex);
    std::vector<FontMetadata> result;
    result.reserve(mFonts.size());
    if (mFallbackFont) {
        result.push_back(mFallbackFont->metadata());
    }
    std::vector<FontMetadata> userFonts;
    for (const auto &[id, font] : mFonts) {
        if (id == kDefaultFontFilename || !font) continue;
        userFonts.push_back(font->metadata());
    }
    std::sort(userFonts.begin(), userFonts.end(), [](const FontMetadata &a, const FontMetadata &b) {
        return a.fileName < b.fileName;
    });
    result.insert(result.end(), userFonts.begin(), userFonts.end());
    return result;
}

std::vector<ExternalFontCandidate> FontManager::scanExternalFonts() const {
    std::filesystem::path importDir;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        importDir = mDataDir / "import";
    }

    std::vector<ExternalFontCandidate> candidates;
    const std::vector<std::filesystem::path> searchRoots = {
        importDir,
        "/sdcard/Fonts",
        "/sdcard/Download",
        "/sdcard/Documents",
        "/storage/emulated/0/Fonts",
        "/storage/emulated/0/Download",
    };

    for (const auto &root : searchRoots) {
        scanDirectoryForFonts(root, 1, candidates);
    }

    // Deduplicate by canonical/lexical path
    std::sort(candidates.begin(), candidates.end(), [](const auto &a, const auto &b) {
        return a.fullPath.string() < b.fullPath.string();
    });
    candidates.erase(std::unique(candidates.begin(), candidates.end(), [](const auto &a, const auto &b) {
        return a.fullPath == b.fullPath;
    }), candidates.end());
    return candidates;
}

std::filesystem::path FontManager::userFontsDir() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mUserFontsDir;
}

std::filesystem::path FontManager::defaultFontPath() const {
    // Check resources/fonts/ first, then resources/
    const auto nested = mResourceDir / "fonts" / std::string(kDefaultFontFilename);
    std::error_code ec;
    if (std::filesystem::exists(nested, ec)) return nested;
    return mResourceDir / std::string(kDefaultFontFilename);
}

std::string FontManager::lastError() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mLastError;
}

} // namespace myanmar_unicode
