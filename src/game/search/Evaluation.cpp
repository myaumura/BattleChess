// Recovered from Macintosh Battle Chess (1991).
// Score positions with the original material and positional tables.

#include "Evaluation.h"
#include <assert.h>
#include <string.h>

namespace evaluation {
    namespace {
        /* Original initialized A5 data, big-endian words in recovery_model.json.
         * Material: 0xfed70; kCentrality: 0xfed7e; pawn rank: 0xfed8e;
         * passed ranks: 0xfed9e; pawn files: 0xfedae; castling: 0xfedbe;
         * attack ranks: 0xfedc2; file masks: 0xfedd2. These are not fitted weights. */
        const int16_t kMaterial[7] = {0, 4096, 2304, 1216, 768, 768, 256};
        const int16_t kCentrality[8] = {3, 2, 1, 0, 0, 1, 2, 3};
        const int16_t kPawnRank[8] = {0, 0, 0, 2, 4, 8, 30, 0};
        const int16_t kPassedRank[8] = {0, 0, 10, 20, 40, 60, 70, 0};
        const int16_t kPawnFile[8] = {0, 0, 2, 5, 6, 2, 0, 0};
        const int16_t kCastleBonus[2] = {4, 32};
        const int16_t kAttackRank[8] = {0, 0, 0, 0, 1, 2, 4, 4};
        const uint16_t kFileMask[8] = {1, 2, 4, 8, 16, 32, 64, 128};
        /* Original initialized direction words at A5 addresses 0xf99e0 and 0xf99f0. */
        const int16_t kRays[8] = {1, -1, 16, -16, 17, -17, 15, -15};
        const int16_t kKnights[8] = {14, -14, 18, -18, 31, -31, 33, -33};

        /* Native helper (no direct original address).
         * Purpose: Make 68000 signed-word wrap explicit without signed overflow in host C. */
        int16_t word(int value) {
            unsigned bits = (unsigned)value & 0xffff;
            return (int16_t)(bits < 0x8000 ? (int)bits : (int)bits - 0x10000);
        }

        /* Native helper (no direct original address).
         * Purpose: Reproduce ASR.W's downward rounding without host signed-shift assumptions. */
        int16_t shiftWord(int value, unsigned bits) {
            int signedValue = word(value), divisor = 1 << bits;
            return (int16_t)(signedValue >= 0 ? signedValue / divisor
                                              : -((-signedValue + divisor - 1) / divisor));
        }

        /* Original: ABS, file offset 0xe614.
         * Purpose: Take a signed-word absolute value, retaining the -32768 wrap case. */
        int16_t absoluteWord(int16_t value) {
            return value < 0 ? word(-value) : value;
        }

        /* Original: PAWNSTRV, file offset 0xf5c2.
         * Purpose: Count set bits in the nonnegative pawn-file masks. */
        int bitCount(uint16_t mask) {
            int count = 0;
            while (mask) {
                count += mask & 1;
                mask >>= 1;
            }
            return count;
        }
    } // namespace

    /* Original: PAWNSTRV, file offset 0xf5fe.
     * Purpose: Penalize doubled and isolated pawn files, including their overlap. */
    int16_t pawns(const BCPawnState *pawns, unsigned side) {
        uint16_t files = pawns->files[side];
        uint16_t isolated = files & ~((files >> 1) | (files * 2));
        return word(-(bitCount(pawns->doubled[side]) * 8 + bitCount(isolated) * 20 +
                      bitCount(pawns->doubled[side] & isolated) * 40));
    }

    /* Original: PIECEPOS, file offset 0xf69e.
     * Purpose: Add the original kMaterial value to the root-fixed positional entry. */
    int16_t piece(const BCEvaluation *evaluation, unsigned piece, unsigned side, unsigned square) {
        assert(piece >= 1 && piece <= 6 && side < 2 && square < 120 && !(square & 0x88));
        return word(evaluation->pieceSquare[side][piece - 1][square] + kMaterial[piece]);
    }

    /* Original: CALCPVTA, file offset 0xe696.
     * Purpose: Build the root-fixed piece-square tables, pawn masks, and static root score. */
    void init(BCEvaluation *evaluation, const game::BCGame *game, unsigned rootSide) {
        const recoveredCore::Position *position = &game->position;
        assert(rootSide < 2 && position->side < 2 && position->opponent < 2);
        memset(evaluation, 0, sizeof *evaluation);
        evaluation->rootSide = (uint8_t)rootSide;
        for (int square = 0; square < 120; ++square) {
            if (square & 0x88)
                continue;
            recoveredCore::Square cell = position->board[square];
            if (!cell.piece || cell.piece == 1)
                continue;
            int16_t value = kMaterial[cell.piece];
            evaluation->materialTotal = word(evaluation->materialTotal + value);
            if (cell.piece == 6)
                evaluation->pawnMaterial = word(evaluation->pawnMaterial + kMaterial[6]);
            evaluation->materialBalance =
                word(evaluation->materialBalance + (cell.side ? -value : value));
        }
        int phaseMaterial = word(evaluation->materialTotal - 0x2000);
        evaluation->phase = (int16_t)((phaseMaterial > 0 ? phaseMaterial : 0) / 0x100);
        unsigned weakerSide = evaluation->materialBalance >= 0;
        int16_t imbalance = absoluteWord(evaluation->materialBalance);
        evaluation->specialEndgame =
            word(evaluation->materialTotal - imbalance) / 2 <= kMaterial[4] * 2 &&
            kMaterial[3] - kMaterial[4] <= imbalance;

        int16_t attacks[2][120] = {{}};
        for (int rank = 0; rank < 8; ++rank) {
            for (int file = 0; file < 8; ++file) {
                int center = 8 - 3 * (kCentrality[file] + kCentrality[rank]);
                if (center < 0)
                    center = 0;
                int16_t value =
                    word(center + shiftWord(kAttackRank[rank] * 3 * (evaluation->phase + 8), 5));
                attacks[0][rank * 16 + file] = value;
                attacks[1][(rank * 16 + file) ^ 0x70] = value;
            }
        }
        for (unsigned side = 0; side < 2; ++side) {
            unsigned enemy = side ^ 1;
            int kingside = game::castlingRights(game, enemy) & 2;
            if (evaluation->phase > 0 && !kingside) {
                for (int direction = 0; direction < 8; ++direction) {
                    int square = position->pieces[enemy][0].square + kRays[direction];
                    if (!(square & 0x88))
                        attacks[side][square] = word(attacks[side][square] +
                                                     shiftWord((evaluation->phase + 8) * 12, 5));
                }
            }
        }

        int16_t sliding[2][2][120] = {{{}}};
        for (int square = 119; square >= 0; --square) {
            if (square & 0x88)
                continue;
            for (unsigned side = 0; side < 2; ++side) {
                for (int direction = 7; direction >= 0; --direction) {
                    unsigned piece = direction < 4 ? 3 : 4;
                    int16_t sum = 0;
                    int unobstructed = 1;
                    for (int target = square + kRays[direction]; !(target & 0x88);
                         target += kRays[direction]) {
                        sum = word(sum + (unobstructed ? attacks[side][target]
                                                       : shiftWord(attacks[side][target], 1)));
                        unsigned blocker = position->board[target].piece;
                        if (blocker && blocker != 2 && blocker != piece)
                            unobstructed = 0;
                        if (blocker == 6)
                            break;
                    }
                    sliding[side][piece - 3][square] =
                        word(sliding[side][piece - 3][square] + shiftWord(sum, 2));
                }
            }
        }

        for (int square = 119; square >= 0; --square) {
            if (square & 0x88)
                continue;
            for (unsigned side = 0; side < 2; ++side) {
                int file = square & 7, rank = side ? 7 - (square >> 4) : square >> 4;
                int center = kCentrality[file] + kCentrality[rank];
                int enemyKing = position->pieces[side ^ 1][0].square;
                /* 0xec1e..0xec26 really masks the whole sum; it is not Manhattan distance. */
                int kingDistance =
                    (square - enemyKing + absoluteWord((square >> 4) - (enemyKing >> 4))) & 7;
                for (unsigned piece = 1; piece <= 6; ++piece) {
                    int16_t value = 0;
                    if (evaluation->specialEndgame && piece != 6) {
                        if (piece == 1) {
                            if (side == weakerSide) {
                                value = word(128 - 16 * kCentrality[rank] - 12 * kCentrality[file]);
                                if (kCentrality[rank] == 3)
                                    value = word(value - 16);
                            } else {
                                value = word(128 - 4 * kingDistance);
                                if (kCentrality[file] == 3 || kCentrality[rank] > 1)
                                    value = word(value - 16);
                            }
                        }
                    } else {
                        switch (piece) {
                        case 1:
                            if (evaluation->phase < 1)
                                value = word(-2 * center);
                            break;
                        case 2:
                            value = shiftWord(
                                word(sliding[side][0][square] + sliding[side][1][square]), 2);
                            break;
                        case 3:
                        case 4:
                            value = sliding[side][piece - 3][square];
                            break;
                        case 5: {
                            int16_t sum = 0;
                            for (int direction = 0; direction < 8; ++direction) {
                                int target = square + kKnights[direction];
                                if (!(target & 0x88))
                                    sum = word(sum + attacks[side][target]);
                            }
                            value = word(shiftWord(sum, 1) - 3 * center);
                            break;
                        }
                        case 6:
                            if (rank != 0 && rank != 7)
                                value = word(kPawnRank[rank] + (rank + 2) * kPawnFile[file] - 12);
                            break;
                        }
                    }
                    evaluation->pieceSquare[side][piece - 1][square] = value;
                }
            }
        }

        uint16_t pawnRanks[2][8] = {{}};
        for (int square = 119; square >= 0; --square) {
            if ((square & 0x88) || position->board[square].piece != 6)
                continue;
            unsigned side = position->board[square].side;
            unsigned rank = side ? 7 - (square >> 4) : square >> 4;
            pawnRanks[side][rank] |= kFileMask[square & 7];
        }
        for (unsigned side = 0; side < 2; ++side) {
            for (int rank = 1; rank < 7; ++rank) {
                evaluation->rootPawns.doubled[side] |=
                    pawnRanks[side][rank] & evaluation->rootPawns.files[side];
                evaluation->rootPawns.files[side] |= pawnRanks[side][rank];
            }
        }
        evaluation->rootScore = word(pawns(&evaluation->rootPawns, position->side) -
                                     pawns(&evaluation->rootPawns, position->opponent));
        for (unsigned side = 0; side < 2; ++side) {
            unsigned enemy = side ^ 1;
            uint16_t current = 0, left = 0, right = 0, open = 255;
            for (int rank = 1; rank < 7; ++rank) {
                open &= ~(current | left | right);
                uint16_t previousAttacks = left | right;
                current = pawnRanks[side][rank];
                left = (current * 2) & 255;
                right = (current >> 1) & 255;
                uint16_t nextLeft = (pawnRanks[side][rank + 1] * 2) & 255;
                uint16_t nextRight = (pawnRanks[side][rank + 1] >> 1) & 255;
                int square = side ? (rank * 16) ^ 0x70 : rank * 16;
                for (unsigned file = 0; file < 8; ++file, ++square) {
                    uint16_t bit = kFileMask[file];
                    int bonus = (left | right) & bit ? 6 : previousAttacks & bit ? 3 : 0;
                    if (nextLeft & bit)
                        bonus += 3;
                    if (nextRight & bit)
                        bonus += 3;
                    if (current & bit)
                        bonus += 3;
                    evaluation->pieceSquare[side][5][square] =
                        word(evaluation->pieceSquare[side][5][square] + bonus);
                    if ((enemy != rootSide || evaluation->phase < 1) && (open & bit))
                        evaluation->pieceSquare[enemy][5][square] =
                            word(evaluation->pieceSquare[enemy][5][square] + kPassedRank[7 - rank]);
                    /* 0xf330 sets ABBC=1, then 0xf3be tests <=0: its rook-bonus body is
                     * unreachable. */
                }
            }
        }
        for (int file = 3; file < 5; ++file) {
            if (position->board[file + 0x10].piece == 6 && position->board[file + 0x10].side == 0)
                evaluation->pieceSquare[0][3][file + 0x20] =
                    word(evaluation->pieceSquare[0][3][file + 0x20] - 20);
            if (position->board[file + 0x60].piece == 6 && position->board[file + 0x60].side == 1)
                evaluation->pieceSquare[1][3][file + 0x50] =
                    word(evaluation->pieceSquare[1][3][file + 0x50] - 20);
        }
        for (int square = 119; square >= 0; --square) {
            if ((square & 0x88) || !position->board[square].piece)
                continue;
            recoveredCore::Square cell = position->board[square];
            int16_t value = piece(evaluation, cell.piece, cell.side, square);
            evaluation->rootScore =
                word(evaluation->rootScore + (cell.side == position->side ? value : -value));
        }
    }

    namespace {
        /* Original: STATEVAL, file offset 0xf6f2.
         * Purpose: Remove one pawn-file occurrence and return its structural-score delta. */
        int16_t removePawn(BCPawnState *next, const BCPawnState *previous, unsigned side,
                           unsigned file) {
            uint16_t keep = (uint16_t)~kFileMask[file];
            next->files[side] = next->doubled[side] | (keep & next->files[side]);
            next->doubled[side] &= keep;
            return word(pawns(next, side) - pawns(previous, side));
        }

        /* Original: STATEVAL, file offset 0xf7e4.
         * Purpose: Move a pawn between files, retaining the original doubled-file approximation. */
        int16_t movePawn(BCPawnState *next, const BCPawnState *previous, unsigned side,
                         unsigned destination, unsigned source) {
            uint16_t added = kFileMask[destination], removed = kFileMask[source];
            next->doubled[side] |= added & next->files[side];
            next->files[side] =
                added | next->doubled[side] | ((uint16_t)~removed & next->files[side]);
            next->doubled[side] &= (uint16_t)~removed;
            return word(pawns(next, side) - pawns(previous, side));
        }
    } // namespace

    /* Original: STATEVAL, file offset 0xf94c.
     * Purpose: Evaluate one pre-PERFORM move against root-fixed tables and per-ply pawn masks. */
    int16_t delta(const BCEvaluation *evaluation, BCPawnState *next, const BCPawnState *previous,
                  unsigned side, game::BCMove move, int16_t captureReferenceScore) {
        assert(next != previous && side < 2);
        unsigned enemy = side ^ 1;
        int16_t delta = 0;
        if (move.special) {
            if (move.piece == 1) {
                unsigned rookTo = (move.to & 7) < 4 ? move.to + 1 : move.to - 1;
                unsigned rookFrom = (move.to & 7) < 4 ? move.to - 2 : move.to + 1;
                delta =
                    word(piece(evaluation, 3, side, rookTo) - piece(evaluation, 3, side, rookFrom) +
                         kCastleBonus[move.from < move.to]);
            } else if (move.piece == 6) {
                unsigned capturedSquare = move.to - (side ? -16 : 16);
                delta = piece(evaluation, 6, enemy, capturedSquare);
            } else {
                /* Promotion reads the OLD next slot at 0xfa6a before the copy at 0xfb18.
                 * Keep this ordering, even though the following copy discards the mask mutation. */
                delta = word(piece(evaluation, move.piece, side, move.from) -
                             piece(evaluation, 6, side, move.from) +
                             removePawn(next, previous, side, move.from & 7));
            }
        }
        if (move.captured) {
            delta = word(delta + piece(evaluation, move.captured, enemy, move.to));
            if (absoluteWord(captureReferenceScore) >= 256 && move.captured != 6 &&
                ((enemy == evaluation->rootSide) == (captureReferenceScore >= 0)))
                delta = word(delta - 16);
        }
        *next = *previous;
        if ((move.special | (move.captured != 0)) & (move.piece == 6))
            delta = word(delta + movePawn(next, previous, side, move.to & 7, move.from & 7));
        if ((move.special & (move.piece == 6)) || move.captured == 6)
            delta = word(delta - removePawn(next, previous, enemy, move.to & 7));
        return word(delta + piece(evaluation, move.piece, side, move.to) -
                    piece(evaluation, move.piece, side, move.from));
    }

} // namespace evaluation
