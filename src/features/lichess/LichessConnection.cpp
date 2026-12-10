#include "features/lichess/LichessConnection.h"
#include "features/lichess/LichessClient.h"
#include <SDL3/SDL_misc.h>
#include <stdexcept>

#ifndef BC_HAVE_LICHESS
#define BC_HAVE_LICHESS 0
#endif

namespace {
    constexpr const char *kDefaultBase = "https://lichess.org";
#if BC_HAVE_LICHESS
    // Generic client name; it identifies the application, never the user.
    constexpr const char *kUserAgent = "BattleChess-native/1.0 (Lichess Board API client)";
#endif
} // namespace

LichessConnection::LichessConnection(const char *server) : testServer(server ? server : "") {
    if (testServer.empty())
        return;
    const size_t host = testServer.rfind("https://", 0) == 0 ? 8 : 7;
    if ((host == 7 && testServer.rfind("http://", 0) != 0) || testServer.size() <= host ||
        testServer[host] == '/' || testServer.find_first_of("?# \t\r\n") != std::string::npos)
        throw std::invalid_argument("BC_LICHESS_URL must be an HTTP(S) base URL");
    while (testServer.back() == '/')
        testServer.pop_back();
}
LichessConnection::~LichessConnection() = default;
LichessConnection &LichessConnection::operator=(LichessConnection &&) noexcept = default;

const char *LichessConnection::baseUrl() const {
    return testServer.empty() ? kDefaultBase : testServer.c_str();
}

bool LichessConnection::usesKeychain() const {
    return !offline && testServer.empty();
}

bool LichessConnection::usesTestServer() const {
    return !testServer.empty();
}

bool LichessConnection::available() const {
    return BC_HAVE_LICHESS || offline;
}

void LichessConnection::request(const std::string &tag, const std::string &method,
                                const std::string &path, const std::string &body, bool sendToken,
                                const std::string &contentType) {
    if (offline) {
        outbox.push_back(method + " " + path + (body.empty() ? "" : " " + body));
        return;
    }
#if BC_HAVE_LICHESS
    if (!client)
        client = std::make_unique<LichessClient>(baseUrl(), kUserAgent);
    client->setToken(token);
    client->request(tag, method, path, body, sendToken, contentType);
#else
    (void)tag;
    (void)sendToken;
    (void)contentType;
#endif
}

void LichessConnection::openStream(const std::string &name, const std::string &method,
                                   const std::string &path, const std::string &form) {
    streamGenerations[name] = ++nextStreamGeneration;
    if (offline) {
        outbox.push_back("STREAM " + name + " " + method + " " + path +
                         (form.empty() ? "" : " " + form));
        return;
    }
#if BC_HAVE_LICHESS
    if (!client)
        client = std::make_unique<LichessClient>(baseUrl(), kUserAgent);
    client->setToken(token);
    client->openStream(name, method, path, form, streamGenerations.at(name));
#endif
}

void LichessConnection::closeStream(const std::string &name) {
    streamGenerations.erase(name);
    if (offline) {
        outbox.push_back("CLOSE " + name);
        return;
    }
#if BC_HAVE_LICHESS
    if (client)
        client->closeStream(name);
#endif
}

std::vector<LichessMessage> LichessConnection::poll() {
#if BC_HAVE_LICHESS
    if (client)
        return client->poll();
#endif
    return {};
}

bool LichessConnection::acceptMessage(const LichessMessage &message) {
    using Kind = LichessMessage::Kind;
    if (message.kind == Kind::response)
        return true;

    auto generation = streamGenerations.find(message.tag);
    if (generation == streamGenerations.end() || generation->second != message.streamGeneration)
        return false;

    if (message.kind == Kind::closed)
        streamGenerations.erase(generation);
    return true;
}

Uint64 LichessConnection::streamGeneration(const std::string &name) const {
    return streamGenerations.at(name);
}

void LichessConnection::openUrl(const std::string &url) {
    if (offline)
        outbox.push_back("OPEN " + url);
    else
        SDL_OpenURL(url.c_str());
}
