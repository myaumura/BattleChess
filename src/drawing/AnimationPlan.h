// Based on recovered Macintosh Battle Chess animation routines.
// Build playback graphs for moves, captures, promotions, and checkmate.

#ifndef BC_ANIMATION_PLAN_H
#define BC_ANIMATION_PLAN_H
#include "Game.h"

namespace animationPlan {
    struct BCAnimationNode {
        uint8_t type, status, next, parallel, source, dest, arg, reserved;
    };
    struct BCAnimationPlan {
        BCAnimationNode nodes[32];
        uint8_t root, last, count;
        uint8_t display[64];
    };
    /* Pure original DOWALK graph. move.special must be zero; split special moves first. */
    int build(BCAnimationPlan *, const uint8_t displayBoard[64], game::BCMove);
    /* BUILDCHE 0x739e: post-move checkmated state, presentation only; never apply to engine. */
    int checkmateMove(const game::BCGame *, game::BCMove *out);
    /* Original recursive prelude: returns 1 or 2 sequential ordinary moves.
     * Promotion returns pawn travel; caller then uses original static PUTPIECE replacement. */
    size_t splitMove(game::BCMove move, game::BCMove out[2]);
} // namespace animationPlan

#endif
