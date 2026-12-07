// Recovered from Macintosh Battle Chess (1991).
// Score positions with the original material and positional tables.

#ifndef BC_EVALUATION_H
#define BC_EVALUATION_H
#include "Game.h"

namespace evaluation {

    /* EDEC: one pair of file masks per side, retained separately at each search ply. */
    struct BCPawnState {
        uint16_t files[2], doubled[2];
    };

    /* CALCPVTA fixes these tables at the root; do not rebuild them at child nodes. */
    struct BCEvaluation {
        int16_t pieceSquare[2][6][120];
        int16_t rootScore, materialTotal, pawnMaterial, materialBalance, phase;
        uint8_t rootSide, specialEndgame;
        BCPawnState rootPawns;
    };

    /* CALCPVTA 0xe696. Requires a valid board, rebuilt lists and original move history. */
    void init(BCEvaluation *evaluation, const game::BCGame *game, unsigned rootSide);
    /* PIECEPOS 0xf69e: kMaterial plus the root-fixed square value. */
    int16_t piece(const BCEvaluation *evaluation, unsigned piece, unsigned side, unsigned square);
    /* PAWNSTRV 0xf5fe: original doubled/isolated-file penalty, not a modern pawn hash. */
    int16_t pawns(const BCPawnState *pawns, unsigned side);
    /* STATEVAL 0xf94c, called BEFORE PERFORM. next and previous must be distinct.
     * Preserve next across siblings: original promotion reads it before the parent copy.
     * captureReferenceScore is the current original global AC8C, not a parent score. */
    int16_t delta(const BCEvaluation *evaluation, BCPawnState *next, const BCPawnState *previous,
                  unsigned movingSide, game::BCMove move, int16_t captureReferenceScore);
} // namespace evaluation

#endif
