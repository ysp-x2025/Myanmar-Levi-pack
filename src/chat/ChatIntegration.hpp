#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>

namespace myanmar_unicode {

class ChatIntegration {
public:
    ChatIntegration() = default;
    ~ChatIntegration() = default;

    void setEnabled(bool chatRendering, bool chatInput, bool chatMessages,
                    bool chatPlayerNames, bool chatHistory);

    void onChatScreenOpened();
    void onChatScreenClosed();
    [[nodiscard]] bool isChatScreenOpen() const noexcept {
        return mChatScreenDepth.load(std::memory_order_acquire) > 0;
    }

    void recordGuiMessage(std::string_view fullString, std::string_view bodyMessage);
    void recordNetworkChatPacket(std::string_view author, std::string_view message);
    void recordOutgoingTextPacket(std::string_view payload);
    void recordCommittedImeText(std::string_view utf8Text);

    [[nodiscard]] bool isKnownChatText(std::string_view text) const;
    [[nodiscard]] bool isKnownPlayerName(std::string_view text) const;

    [[nodiscard]] std::uint64_t incomingMessageCount() const noexcept {
        return mIncomingCount.load(std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint64_t outgoingMessageCount() const noexcept {
        return mOutgoingCount.load(std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint64_t imeCommitCount() const noexcept {
        return mImeCommitCount.load(std::memory_order_relaxed);
    }

    void reset();

private:
    static constexpr std::size_t kMaxRecentMessages = 128;

    std::atomic_bool mChatRendering{true};
    std::atomic_bool mChatInput{true};
    std::atomic_bool mChatMessages{true};
    std::atomic_bool mChatPlayerNames{true};
    std::atomic_bool mChatHistory{true};

    std::atomic_int mChatScreenDepth{0};
    std::atomic<std::uint64_t> mIncomingCount{0};
    std::atomic<std::uint64_t> mOutgoingCount{0};
    std::atomic<std::uint64_t> mImeCommitCount{0};

    mutable std::mutex mMutex;
    std::deque<std::string> mRecentMessages;
    std::deque<std::string> mRecentPlayerNames;
};

} // namespace myanmar_unicode
