// Based on recovered Macintosh Battle Chess animation routines.
// Prepare special-move sequences and the presentation-only checkmate capture.

#include "AnimationPlan.h"

namespace animationPlan {
    /* Original: DOWALK, file offset 0xd3bc.
     * Purpose: Translate its special-move prelude into sequential ordinary moves. */
    size_t splitMove(game::BCMove move, game::BCMove out[2]) {
        if (!out)
            return 0;
        if (!move.special) {
            out[0] = move;
            return 1;
        }
        if (move.piece != 1 && move.piece != 6) {
            move.special = 0;
            move.piece = 6;
            out[0] = move;
            return 1;
        }
        if (move.piece == 6) {
            unsigned intermediate = (move.from & 0x70) | (move.to & 7);
            out[0] = game::BCMove{(uint16_t)intermediate, move.from, 0, 6, 6};
            out[1] = game::BCMove{move.to, (uint16_t)intermediate, 0, 6, 0};
        } else {
            out[0] = move;
            out[0].special = 0;
            out[0].captured = 0;
            out[1] = game::BCMove{(uint16_t)((move.to & 0xf0) | ((move.to & 7) == 6 ? 5 : 3)),
                                  (uint16_t)((move.from & 0xf0) | ((move.to & 7) == 6 ? 7 : 0)), 0,
                                  3, 0};
        }
        return 2;
    }

    /* BUILDCHE 0x739e and DOCHECKM 0x716a. The original null record at
     * 0xf99d8 is {8,8,0,0,0}; moving piece zero suppresses DOWALK. */
    /* Original: BUILDCHE, file offset 0x739e.
     * Purpose: Choose the presentation-only king capture used by DOCHECKM (0x716a). */
    int checkmateMove(const game::BCGame *game, game::BCMove *out) {
        if (!game || !out || game->position.side > 1 || game->position.opponent > 1)
            return 0;
        *out = game::BCMove{8, 8, 0, 0, 0};
        if (!game->historyCount || !game::inCheck(game))
            return 0;
        const recoveredCore::Position *position = &game->position;
        unsigned target = position->pieces[position->side][0].square, side = position->opponent;
        game::BCMove last = game->history[game->historyCount - 1];
        if (!last.piece)
            return 0;
        if (game::pieceAttacks(position, last.piece, side, last.to, target)) {
            *out = game::BCMove{(uint16_t)target, last.to, 0, last.piece, 1};
            return 1;
        }
        for (int i = 1; i <= position->lastPiece[side] && i < 16; i++) {
            recoveredCore::PieceEntry entry = position->pieces[side][i];
            if (entry.piece &&
                game::pieceAttacks(position, entry.piece, side, entry.square, target)) {
                *out = game::BCMove{(uint16_t)target, entry.square, 0, entry.piece, 1};
                return 1;
            }
        }
        return 0;
    }
} // namespace animationPlan
