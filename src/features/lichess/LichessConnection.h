#ifndef BC_LICHESS_CONNECTION_H
#define BC_LICHESS_CONNECTION_H

#include <SDL3/SDL_stdinc.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class LichessClient;
struct LichessMessage;

class LichessConnection {
#ifdef BC_HAVE_LICHESS
    std::unique_ptr<LichessClient> client;
#endif
    std::string testServer;
    Uint64 nextStreamGeneration = 0;
    std::unordered_map<std::string, Uint64> streamGenerations;

  public:
    bool offline = false;            // Smoke checks record requests instead of sending them.
    std::vector<std::string> outbox; // Recorded requests in offline mode.
    std::string token, username;
    bool tokenFromPrompt = false, connecting = false, connected = false;
    Uint64 reconnectEventsAt = 0;

    explicit LichessConnection(const char *testServer = nullptr);
    ~LichessConnection();
    LichessConnection &operator=(LichessConnection &&) noexcept;
    const char *baseUrl() const;
    bool usesKeychain() const;
    bool usesTestServer() const;
    bool available() const;
    void request(const std::string &tag, const std::string &method, const std::string &path,
                 const std::string &body = "", bool sendToken = true,
                 const std::string &contentType = "");
    void openStream(const std::string &name, const std::string &method, const std::string &path,
                    const std::string &form = "");
    void closeStream(const std::string &name);
    std::vector<LichessMessage> poll();
    bool acceptMessage(const LichessMessage &message);
    Uint64 streamGeneration(const std::string &name) const;
    void openUrl(const std::string &url);
};

#endif
