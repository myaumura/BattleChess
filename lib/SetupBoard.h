#ifndef BC_SETUP_BOARD_H
#define BC_SETUP_BOARD_H
#include "Game.h"

namespace setupBoard {
    /* CHECKBOA 0x6eb8: NULL means valid; original error priority/text. */
    const char *validate(const Position *position);
    int commit(game::BCGame *game, const Position *position);
} // namespace setupBoard

#endif
