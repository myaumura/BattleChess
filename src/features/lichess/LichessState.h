#ifndef BC_LICHESS_STATE_H
#define BC_LICHESS_STATE_H

#include "features/lichess/LichessConnection.h"
#include "features/lichess/LichessProtocol.h"
#include <deque>

struct LichessGame {
    // The current or last online game.
    std::string id, color, opponent, speed;
    bool active = false, ready = false, onlineSession = false;
    LichessGameFull meta;
    LichessGameState state;
    Uint64 stateAt = 0;
    Uint64 reconnectAt = 0;
    bool opponentOffersDraw = false, drawPrompted = false, opponentGone = false;
    bool fastPending = false; // The pending animation is an online Fast one.
};

struct LichessLobby {
    // A game we asked for (AI, challenge, seek, accepted challenge) opens directly; games
    // already running on the account are offered for resuming instead of taking over.
    bool expectingGame = false, challenging = false, seeking = false;
    size_t timeControl = 0;

    // Games in progress on the account (GET /api/account/playing and the event stream).
    struct Game {
        std::string id, color, opponent, speed;
        bool myTurn = false, boardPlayable = true;
        long long secondsLeft = -1;
    };

    std::vector<Game> games;
    // The lobby: a modal list of running games and incoming challenges.
    bool open = false, openOnConnect = false;
    int selection = 0, pressed = -1, clickRow = -1;
    Uint64 clickAt = 0;
    std::string status;
    std::deque<LichessChallenge> challenges;
    std::string promptedChallenge;
};

/* Native Lichess session state (ApplicationLichess.cpp); no original counterpart.
 * The SDL thread owns all of it; the client only moves bytes. */
struct LichessState {
    explicit LichessState(const char *testServer = nullptr) : connection(testServer) {
    }

    LichessConnection connection;
    LichessGame game;
    LichessLobby lobby;
    enum class PuzzleFetch { none, guest, account };
    PuzzleFetch fetchingPuzzle = PuzzleFetch::none;
    struct PuzzleAttempt {
        std::string id;
        std::vector<game::BCMove> solution;
        bool syncResult = false;
        size_t nextMove = 0;
        bool submitted = false;
        bool usedHint = false;
    };
    std::optional<PuzzleAttempt> puzzle;
    std::string pendingPuzzleResult;
    LichessAnimationPolicy policy = LichessAnimationPolicy::automatic;

    void openGameStream();
    void closeGameStream();
    bool acceptMessage(const LichessMessage &message);
};

#endif
