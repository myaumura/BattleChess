// Recovered from Macintosh Battle Chess (1991).
// Validate custom board positions and commit them to the game.

#ifndef BC_SETUP_BOARD_H
#define BC_SETUP_BOARD_H
#include "Game.h"

namespace setupBoard {
    /* CHECKBOA 0x6eb8: NULL means valid; original error priority/text. */
    const char *validate(const recoveredCore::Position *position);
    int commit(game::BCGame *game, const recoveredCore::Position *position);
} // namespace setupBoard

#endif
