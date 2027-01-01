#include "Remote.h"
#include <csignal>
#include <random>

// One browser connection, kept open between requests.
class Remote::Connection final : public juce::Thread
{
public:
    Connection (Remote& server, juce::StreamingSocket* accepted) : juce::Thread ("tablet"), owner (server), socket (accepted) {}

    ~Connection() override
    {
        signalThreadShouldExit();
        stopThread (2000);
    }

    void run() override
    {
        std::string buffer;
        char chunk[2048];
        auto idleSince = juce::Time::getMillisecondCounter();

        while (! threadShouldExit() && juce::Time::getMillisecondCounter() - idleSince < 15000)
        {
            const auto ready = socket->waitUntilReady (true, 200);

            if (ready == 0)
                continue;

            const auto count = ready > 0 ? socket->read (chunk, (int) sizeof (chunk), false) : -1;

            if (count <= 0)
                return;

            idleSince = juce::Time::getMillisecondCounter();
            buffer.append (chunk, (size_t) count);

            for (HttpRequest request;;)
            {
                const auto parsed = parseHttp (buffer, request);

                if (parsed == HttpParse::incomplete)
                    break;

                if (parsed == HttpParse::bad || ! send (owner.respond (request)))
                    return;
            }
        }
    }

private:
    bool send (const std::string& reply)
    {
        for (size_t sent = 0; sent < reply.size();)
        {
            const auto count = socket->write (reply.data() + sent, (int) (reply.size() - sent));

            if (count <= 0)
                return false;

            sent += (size_t) count;
        }

        return true;
    }

    Remote& owner;
    std::unique_ptr<juce::StreamingSocket> socket;
};

Remote::Remote (std::string pageToServe, juce::String pairingCode)
    : juce::Thread ("tablet server"), page (std::move (pageToServe)), secret (std::move (pairingCode))
{
}

Remote::~Remote() { stop(); }

juce::String Remote::newCode()
{
    std::random_device random;
    std::uniform_int_distribution<int> digits (0, 999999);
    return juce::String (digits (random)).paddedLeft ('0', 6);
}

bool Remote::start (int port)
{
    // A tablet that drops off mid-reply must not end the app.
    std::signal (SIGPIPE, SIG_IGN);

    if (! listener.createListener (port))
        return false;

    startThread();
    return true;
}

void Remote::stop()
{
    signalThreadShouldExit();
    listener.close();
    stopThread (2000);
    connections.clear();
}

void Remote::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<juce::StreamingSocket> accepted (listener.waitForNextConnection());

        for (int i = connections.size(); --i >= 0;)
            if (! connections[i]->isThreadRunning())
                connections.remove (i);

        if (accepted != nullptr && ! threadShouldExit() && connections.size() < 12)
            connections.add (new Connection (*this, accepted.release()))->startThread();
    }
}

void Remote::setState (const juce::String& json)
{
    const juce::ScopedLock lock (stateLock);
    state = json.toStdString();
}

bool Remote::seenWithin (int milliseconds) const
{
    const auto seen = lastSeen.load();
    return seen != 0 && juce::Time::getMillisecondCounter() - seen < (juce::uint32) milliseconds;
}

std::string Remote::respond (const HttpRequest& request)
{
    if (request.method == "GET" && request.path == "/")
        return httpResponse ("200 OK", "text/html; charset=utf-8", page);

    const auto isState = request.method == "GET" && request.path == "/api/state";
    const auto isCommand = request.method == "POST" && request.path == "/api/command";

    if (! isState && ! isCommand)
        return httpResponse ("404 Not Found", "text/plain", "Not found");

    // Too many wrong guesses locks everyone out until it is turned on again.
    if (wrongCodes >= maxWrongCodes)
        return httpResponse ("403 Forbidden", "text/plain", "Locked");

    const auto given = request.headers.find ("x-pad-code");

    if (given == request.headers.end() || given->second != secret.toStdString())
    {
        if (given != request.headers.end())
            ++wrongCodes;

        return httpResponse ("401 Unauthorized", "text/plain", "Wrong code");
    }

    wrongCodes = 0;
    lastSeen = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());

    if (isCommand)
    {
        if (onCommands != nullptr)
            onCommands (juce::StringArray::fromLines (juce::String::fromUTF8 (request.body.data(),
                                                                             (int) request.body.size())));

        return httpResponse ("200 OK", "text/plain", "ok");
    }

    const juce::ScopedLock lock (stateLock);
    return httpResponse ("200 OK", "application/json", state);
}
