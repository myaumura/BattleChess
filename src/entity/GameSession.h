#ifndef BC_GAME_SESSION_H
#define BC_GAME_SESSION_H

#include "Game.h"
#include <optional>
#include <string>
#include <vector>

/* Native session: committed positions, undo/replay history and pending presentation. */
struct GameSession {
    game::BCGame game{};
    std::vector<game::BCGame> past, future;
    std::vector<game::BCMove> promotion;
    int selected = -1;
    bool mateAnimationDone = false;
    bool endingAnnounced = false;
    bool promotionWalk = false;
    bool computerRequested = false;
    bool bookEligible = true;
    bool pendingSent = false;
    std::optional<size_t> importedEnding; // Ply count at the end of a finished imported game.
    std::string recordedResult;
    std::optional<game::BCMove> pending;
    recoveredCore::Position animationBefore{};
    GameSession();
    bool apply(game::BCMove move, bool animate = true, bool computerMove = false);
    void click(int display);
    void undo();
    void replay();
};

#endif
