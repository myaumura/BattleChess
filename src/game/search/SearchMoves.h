// Recovered from Macintosh Battle Chess (1991).
// Generate search moves in the original traversal order.

#ifndef BC_SEARCH_MOVES_H
#define BC_SEARCH_MOVES_H
#include "Game.h"

namespace searchMoves {
    /* SEARCHLO callback: return nonzero to stop. Restore the supplied game's board,
     * piece-list holes/order, side and history before returning to the generator.
     * Unlike INITMOVG, SEARCHSM visits directly and has no 80-move buffer cap. */
    using BCSearchVisit = int (*)(void *context, game::BCMove move);
    int capturesTo(const game::BCGame *, unsigned target, BCSearchVisit, void *);
    int quietFrom(const game::BCGame *, unsigned from, BCSearchVisit, void *);
    int castles(const game::BCGame *, BCSearchVisit, void *);
    int enPassant(const game::BCGame *, BCSearchVisit, void *);
} // namespace searchMoves

#endif
