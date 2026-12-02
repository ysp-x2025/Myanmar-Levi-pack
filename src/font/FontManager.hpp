#pragma once

#include "font/FontLoader.hpp"
#include "mod/Config.hpp"

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace myanmar_unicode {

struct ExternalFontCandidate {
    std::string fileName;
    std::filesystem::path fullPath;
    uint64_t fileSize{};
};

class FontManager {
public:
    FontManager() = default;
    ~FontManager() = default;

    bool initialize(const std::filesystem::path &resourceDir,
                    const std::filesystem::path &dataDir,
                    const ModConfig &config,
                    std::string *outError = nullptr);

    void shutdown();

    bool importFont(const std::filesystem::path &sourcePath,
                    std::string &outImportedFileName,
                    std::string &outError);

    bool deleteFont(const std::string &fileName, std::string &outError);

    void reloadUserFonts(const std::vector<std::string> &importedList);
    void clearAllGlyphCaches();

    [[nodiscard]] std::shared_ptr<LoadedFont> defaultFallbackFont() const;
    [[nodiscard]] std::shared_ptr<LoadedFont> getFontOrDefault(const std::string &requestedName) const;

    [[nodiscard]] std::vector<FontMetadata> listInstalledFonts() const;
    [[nodiscard]] std::vector<ExternalFontCandidate> scanExternalFonts() const;

    [[nodiscard]] std::filesystem::path userFontsDir() const;
    [[nodiscard]] std::filesystem::path defaultFontPath() const;
    [[nodiscard]] std::string lastError() const;

private:
    std::shared_ptr<LoadedFont> loadFontInternal(const std::filesystem::path &path,
                                                 const std::string &id,
                                                 bool isFallback,
                                                 std::string *outError);

    mutable std::mutex mMutex;
    FontLoader mLoader;
    std::filesystem::path mResourceDir;
    std::filesystem::path mDataDir;
    std::filesystem::path mUserFontsDir;
    std::shared_ptr<LoadedFont> mFallbackFont;
    std::unordered_map<std::string, std::shared_ptr<LoadedFont>> mFonts;
    std::string mLastError;
};

} // namespace myanmar_unicode
