// Based on recovered Macintosh Battle Chess animation routines.
// Validate and initialize an ordinary-move animation graph.

#include "AnimationPlan.h"
#include "animation/MoveAnimationPlan.h"
#include <string.h>

namespace animationPlan {
    namespace {
        // Native decomposition of DOWALK (0xd3bc); these are not separate original routines.
        uint8_t displaySquare(uint16_t engineSquare) {
            return (engineSquare & 7) | (((engineSquare >> 1) & 0x38) ^ 0x38);
        }
    } // namespace

    /* Original: DOWALK, file offset 0xd3bc.
     * Purpose: Build the ordinary-move choreography graph with original branch and node order. */
    int build(BCAnimationPlan *plan, const uint8_t board[64], game::BCMove move) {
        if (!plan || !board || move.special || (move.to & 0x88) || (move.from & 0x88) ||
            move.to > 0x77 || move.from > 0x77 || move.piece < 1 || move.piece > 6 ||
            move.captured > 6)
            return 0;
        memset(plan, 0, sizeof(*plan));
        memcpy(plan->display, board, 64);
        uint8_t source = displaySquare(move.from);
        uint8_t destination = displaySquare(move.to);
        if (!board[source] || (move.captured && !board[destination]) || source == destination)
            return 0;

        detail::MoveAnimationPlan choreography(*plan, board, move, source, destination);
        choreography.build();
        return plan->count <= 32;
    }
} // namespace animationPlan
