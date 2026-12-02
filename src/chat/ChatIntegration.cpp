#include "chat/ChatIntegration.hpp"
#include "text/MyanmarShaper.hpp"

#include <algorithm>

namespace myanmar_unicode {

namespace {
std::string stripMinecraftColors(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (static_cast<unsigned char>(input[i]) == 0xC2 &&
            i + 1 < input.size() &&
            static_cast<unsigned char>(input[i + 1]) == 0xA7 &&
            i + 2 < input.size()) {
            i += 2;
            continue;
        }
        out.push_back(input[i]);
    }
    return out;
}
} // namespace

void ChatIntegration::setEnabled(bool chatRendering, bool chatInput, bool chatMessages,
                                 bool chatPlayerNames, bool chatHistory) {
    mChatRendering.store(chatRendering, std::memory_order_relaxed);
    mChatInput.store(chatInput, std::memory_order_relaxed);
    mChatMessages.store(chatMessages, std::memory_order_relaxed);
    mChatPlayerNames.store(chatPlayerNames, std::memory_order_relaxed);
    mChatHistory.store(chatHistory, std::memory_order_relaxed);
}

void ChatIntegration::onChatScreenOpened() {
    mChatScreenDepth.fetch_add(1, std::memory_order_acq_rel);
}

void ChatIntegration::onChatScreenClosed() {
    int cur = mChatScreenDepth.load(std::memory_order_acquire);
    while (cur > 0 && !mChatScreenDepth.compare_exchange_weak(cur, cur - 1, std::memory_order_acq_rel)) {
    }
}

void ChatIntegration::recordGuiMessage(std::string_view fullString, std::string_view bodyMessage) {
    const std::string cleanFull = stripMinecraftColors(fullString);
    const std::string cleanBody = stripMinecraftColors(bodyMessage);
    if (cleanFull.empty() && cleanBody.empty()) return;

    std::lock_guard<std::mutex> lock(mMutex);
    if (!cleanFull.empty()) {
        if (mRecentMessages.size() >= kMaxRecentMessages) mRecentMessages.pop_front();
        mRecentMessages.push_back(cleanFull);
    }
    if (!cleanBody.empty() && cleanBody != cleanFull) {
        if (mRecentMessages.size() >= kMaxRecentMessages) mRecentMessages.pop_front();
        mRecentMessages.push_back(cleanBody);
    }
    mIncomingCount.fetch_add(1, std::memory_order_relaxed);
}

void ChatIntegration::recordNetworkChatPacket(std::string_view author, std::string_view message) {
    const std::string cleanAuthor = stripMinecraftColors(author);
    const std::string cleanMsg = stripMinecraftColors(message);

    std::lock_guard<std::mutex> lock(mMutex);
    if (!cleanAuthor.empty()) {
        if (mRecentPlayerNames.size() >= kMaxRecentMessages) mRecentPlayerNames.pop_front();
        mRecentPlayerNames.push_back(cleanAuthor);
    }
    if (!cleanMsg.empty()) {
        if (mRecentMessages.size() >= kMaxRecentMessages) mRecentMessages.pop_front();
        mRecentMessages.push_back(cleanMsg);
    }
    mIncomingCount.fetch_add(1, std::memory_order_relaxed);
}

void ChatIntegration::recordOutgoingTextPacket(std::string_view payload) {
    if (!payload.empty()) {
        mOutgoingCount.fetch_add(1, std::memory_order_relaxed);
    }
}

void ChatIntegration::recordCommittedImeText(std::string_view utf8Text) {
    if (utf8Text.empty()) return;
    if (MyanmarShaper::containsMyanmarOrExtended(utf8Text)) {
        mImeCommitCount.fetch_add(1, std::memory_order_relaxed);
    }
}

bool ChatIntegration::isKnownChatText(std::string_view text) const {
    if (text.empty()) return false;
    const std::string clean = stripMinecraftColors(text);
    if (clean.empty()) return false;

    std::lock_guard<std::mutex> lock(mMutex);
    for (auto it = mRecentMessages.rbegin(); it != mRecentMessages.rend(); ++it) {
        if (it->find(clean) != std::string::npos || clean.find(*it) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool ChatIntegration::isKnownPlayerName(std::string_view text) const {
    if (text.empty()) return false;
    const std::string clean = stripMinecraftColors(text);
    if (clean.empty()) return false;

    std::lock_guard<std::mutex> lock(mMutex);
    for (auto it = mRecentPlayerNames.rbegin(); it != mRecentPlayerNames.rend(); ++it) {
        if (*it == clean || clean.find(*it) != std::string::npos) {
            return true;
        }
    }
    return false;
}

void ChatIntegration::reset() {
    mChatScreenDepth.store(0, std::memory_order_release);
    std::lock_guard<std::mutex> lock(mMutex);
    mRecentMessages.clear();
    mRecentPlayerNames.clear();
}

} // namespace myanmar_unicode
