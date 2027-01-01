#pragma once

#include "Http.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>

// Serves the tablet page on the local network. The page itself is open to
// anyone; reading or changing anything needs the pairing code. There is no
// encryption, so use it only on a network you trust.
class Remote final : private juce::Thread
{
public:
    Remote (std::string pageToServe, juce::String pairingCode);
    ~Remote() override;

    static juce::String newCode(); // six random digits

    bool start (int port); // port 0 picks a free one
    void stop();
    int port() const { return listener.getBoundPort(); }
    const juce::String& code() const { return secret; }

    // Called on a server thread with the commands of one request.
    std::function<void (const juce::StringArray&)> onCommands;

    void setState (const juce::String& json);
    bool seenWithin (int milliseconds) const;

    // The reply to one request.
    std::string respond (const HttpRequest& request);

private:
    class Connection;

    void run() override;

    static constexpr int maxWrongCodes = 10;

    const std::string page;
    const juce::String secret;
    juce::StreamingSocket listener;
    juce::OwnedArray<Connection> connections;
    juce::CriticalSection stateLock;
    std::string state { "{}" };
    std::atomic<int> wrongCodes { 0 };
    std::atomic<juce::uint32> lastSeen { 0 };
};
