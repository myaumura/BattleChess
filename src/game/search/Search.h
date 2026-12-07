// Recovered from Macintosh Battle Chess (1991).
// Select moves using the recovered search and evaluation routines.

#ifndef BC_SEARCH_H
#define BC_SEARCH_H
#include "Game.h"
#include "Evaluation.h"
#include <stdint.h>

namespace search {

    /* Original EDEC scratch slots survive separate FINDMOVE calls. Zero once when
     * creating the native computer-player session, not between moves. */
    struct BCSearchSession {
        evaluation::BCPawnState pawns[25];
    };

    /* Native host boundary: monotonic milliseconds; poll returns 0 to continue,
     * 1 to force the current best move, or -1 to cancel without playing it. */
    struct BCSearchLimits {
        unsigned maxDepth;
        int mateSearch;
        int32_t seconds;
        uint64_t (*milliseconds)(void *context);
        int (*poll)(void *context);
        void *context;
        BCSearchSession *session;
    };

    struct BCSearchResult {
        game::BCMove move;
        game::BCMove variation[24];
        int16_t score;
        unsigned depth;
        uint64_t candidates;
        int hasMove, cancelled, interrupted;
    };

    /* FINDMOVE 0x160b4 and its original selective search. Does not mutate game.
     * Clock/poll callbacks may be NULL for deterministic depth-limited checks. */
    int find(const game::BCGame *game, const BCSearchLimits *limits, uint32_t *randomState,
             BCSearchResult *result);
} // namespace search

#endif
