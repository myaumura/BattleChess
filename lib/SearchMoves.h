#ifndef BC_SEARCH_MOVES_H
#define BC_SEARCH_MOVES_H
#include "Game.h"

namespace searchMoves {
    /* SEARCHLO callback: return nonzero to stop. Restore the supplied game's board,
     * piece-list holes/order, side and history before returning to the generator.
     * Unlike INITMOVG, SEARCHSM visits directly and has no 80-move buffer cap. */
    using BCSearchVisit = int (*)(void *context, BCMove move);
    int capturesTo(const BCGame *, unsigned target, BCSearchVisit, void *);
    int quietFrom(const BCGame *, unsigned from, BCSearchVisit, void *);
    int castles(const BCGame *, BCSearchVisit, void *);
    int enPassant(const BCGame *, BCSearchVisit, void *);
} // namespace searchMoves

#endif
