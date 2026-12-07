#include "Evaluation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Native test helper (no original address).
 * Purpose: Build a sparse, valid root for arithmetic checks independent of move generation. */
static game::BCGame kings(void) {
    game::BCGame game = {};
    recoveredCore::insertPiece(&game.position, 1, 0, 0x04);
    recoveredCore::insertPiece(&game.position, 1, 1, 0x74);
    game.position.side = 0;
    game.position.opponent = 1;
    recoveredCore::calculatePieceLists(&game.position);
    return game;
}

/* Native recovery checks (no original address).
 * Purpose: Check CALCPVTA/STATEVAL assembly boundaries, including nonstandard mask ordering. */
int main(void) {
    game::BCGame game;
    game::init(&game);
    evaluation::BCEvaluation evaluation;
    evaluation::init(&evaluation, &game, 0);
    assert(evaluation.materialTotal == 19712);
    assert(evaluation.pawnMaterial == 4096);
    assert(evaluation.materialBalance == 0 && evaluation.phase == 45);
    assert(!evaluation.specialEndgame && evaluation.rootScore == 0);
    assert(evaluation.rootPawns.files[0] == 255 && evaluation.rootPawns.files[1] == 255);
    assert(!evaluation.rootPawns.doubled[0] && !evaluation.rootPawns.doubled[1]);
    /* ED8E/EDAE rank-file values plus F1F8 support bonuses: e2=15, e4=20. */
    assert(evaluation.pieceSquare[0][5][0x14] == 15);
    assert(evaluation.pieceSquare[0][5][0x34] == 20);
    evaluation::BCPawnState next = {};
    assert(evaluation::delta(&evaluation, &next, &evaluation.rootPawns, 0,
                             game::BCMove{0x34, 0x14, 0, 6, 0}, 0) == 5);
    assert(memcmp(&next, &evaluation.rootPawns, sizeof next) == 0);

    evaluation::BCPawnState masks = {{1, 0}, {0, 0}};
    assert(evaluation::pawns(&masks, 0) == -20);
    masks.doubled[0] = 1;
    assert(evaluation::pawns(&masks, 0) == -68);
    masks.files[0] = 3;
    assert(evaluation::pawns(&masks, 0) == -8);

    game = kings();
    evaluation::init(&evaluation, &game, 0);
    assert(!evaluation.specialEndgame && !evaluation.phase && !evaluation.rootScore);
    assert(evaluation.pieceSquare[0][0][0x04] == -6);
    assert(evaluation.pieceSquare[0][0][0x33] == 0);
    recoveredCore::insertPiece(&game.position, 2, 0, 0x33);
    recoveredCore::calculatePieceLists(&game.position);
    evaluation::init(&evaluation, &game, 0);
    /* E7B2 identifies the weaker side; EC1E uses the masked distance, not Manhattan. */
    assert(evaluation.specialEndgame && evaluation.materialBalance == 2304);
    assert(evaluation.pieceSquare[0][0][0x04] == 84);
    assert(evaluation.pieceSquare[1][0][0x74] == 64);
    assert(evaluation.rootScore == 2324);

    /* E718 adds each material value as a word: thirty queens wrap 69120 to 3584. */
    game = kings();
    unsigned placed[2] = {0, 0};
    for (unsigned square = 0; square < 120; ++square) {
        if ((square & 0x88) || game.position.board[square].piece)
            continue;
        unsigned side = placed[0] < 15 ? 0 : 1;
        if (placed[side] == 15)
            break;
        recoveredCore::insertPiece(&game.position, 2, side, square);
        ++placed[side];
    }
    recoveredCore::calculatePieceLists(&game.position);
    evaluation::init(&evaluation, &game, 0);
    assert(evaluation.materialTotal == 3584 && evaluation.phase == 0);

    /* Zero positional tables isolate the original STATEVAL material and mask arithmetic. */
    memset(&evaluation, 0, sizeof evaluation);
    evaluation.rootSide = 0;
    evaluation.pieceSquare[0][2][0x33] = 32760;
    assert(evaluation::piece(&evaluation, 3, 0, 0x33) == -31560);
    evaluation.pieceSquare[0][2][0x33] = 0;
    evaluation::BCPawnState previous = {};
    game::BCMove capture = {0x33, 0x03, 0, 3, 4};
    assert(evaluation::delta(&evaluation, &next, &previous, 0, capture, -255) == 768);
    assert(evaluation::delta(&evaluation, &next, &previous, 0, capture, -256) == 752);
    assert(evaluation::delta(&evaluation, &next, &previous, 0, capture, 256) == 768);
    assert(evaluation::delta(&evaluation, &next, &previous, 1, capture, 256) == 752);
    assert(evaluation::delta(&evaluation, &next, &previous, 0, game::BCMove{6, 4, 1, 1, 0}, 0) ==
           32);
    assert(evaluation::delta(&evaluation, &next, &previous, 0, game::BCMove{2, 4, 1, 1, 0}, 0) ==
           4);

    previous = evaluation::BCPawnState{{1, 2}, {0, 0}};
    assert(evaluation::delta(&evaluation, &next, &previous, 0, game::BCMove{0x51, 0x40, 1, 6, 0},
                             0) == 236);
    assert(next.files[0] == 2 && next.files[1] == 0);
    /* FA6A reads the stale child mask for promotion, then FB18 overwrites that mask. */
    previous = evaluation::BCPawnState{{1, 0}, {0, 0}};
    next = previous;
    assert(evaluation::delta(&evaluation, &next, &previous, 0, game::BCMove{0x70, 0x60, 1, 2, 0},
                             0) == 2068);
    assert(next.files[0] == 1);
    next = evaluation::BCPawnState{{3, 0}, {0, 0}};
    assert(evaluation::delta(&evaluation, &next, &previous, 0, game::BCMove{0x70, 0x60, 1, 2, 0},
                             0) == 2048);
    assert(next.files[0] == 1);
    puts("Original evaluation tables, word arithmetic, special moves and pawn masks passed");
}
