// Recovered from Macintosh Battle Chess (1991).
// Generate legal moves and apply moves to the recovered game state.

#include "Game.h"
#include <stdlib.h>
#include <string.h>

namespace game {
    namespace {
        /* DATA words at 0xf99e0/0xf99f0/0xf9a00 in recovery_model.json.
         * No Swift engine code is used. This is the board-only INITMOVG/PERFORM path;
         * SEARCH evaluation, opening book, repetition and UI flow are not translated.
         */
        const int kRaySteps[8] = {1, -1, 16, -16, 17, -17, 15, -15};
        const int kKnightSteps[8] = {14, -14, 18, -18, 31, -31, 33, -33};
        const int kPawnSteps[2] = {16, -16};
        /* Native helper (no direct original address).
         * Purpose: Check record bounds before trusted move handling, not validate chess geometry.
         */
        int moveRecordValid(const BCGame *game, BCMove move) {
            return game && recoveredCore::isBoardSquare(move.to) &&
                   recoveredCore::isBoardSquare(move.from) && move.piece && move.piece <= 6 &&
                   move.captured <= 6 && game->position.side <= 1 && game->position.opponent <= 1;
        }

        /* CALCATTA 0xc11a + PIECEATT 0xc23e. Build the single displacement's
         * table entry from the original DATA masks rather than storing 239 entries.
         */
        /* Original: PIECEATT, file offset 0xc23e.
         * Purpose: Test displacement and blockers using CALCATTA (0xc11a) masks. */
        int pieceAttacksGeometry(const recoveredCore::Position *position, int piece, int side,
                                 int from, int to) {
            int displacement = to - from;
            int attackMask = 0;
            int step = 0;
            if (piece == 6)
                return abs(displacement - kPawnSteps[side]) == 1;
            for (int direction = 7; direction >= 0; --direction) {
                for (int distance = 1; distance < 8; ++distance) {
                    if (displacement == kRaySteps[direction] * distance) {
                        attackMask = 2 + (direction < 4 ? 4 : 8);
                        step = kRaySteps[direction];
                        if (distance == 1)
                            attackMask += 1;
                    }
                }
                if (displacement == kKnightSteps[direction]) {
                    attackMask = 16;
                    step = kKnightSteps[direction];
                }
            }
            if (piece < 1 || piece > 5 || !(attackMask & (1 << (piece - 1))))
                return 0;
            if (piece == 1 || piece == 5)
                return 1;
            int square = from;
            do {
                square += step;
            } while (square != to && position->board[square].piece == 0);
            return square == to;
        }
    } // namespace

    /* Native helper (no direct original address).
     * Purpose: Validate arguments before the PIECEATT translation (file offset 0xc23e). */
    int pieceAttacks(const recoveredCore::Position *position, unsigned piece, unsigned side,
                     unsigned from, unsigned to) {
        if (!position || side > 1 || piece < 1 || piece > 6 ||
            !recoveredCore::isBoardSquare((int)from) || !recoveredCore::isBoardSquare((int)to))
            return 0;
        return pieceAttacksGeometry(position, (int)piece, (int)side, (int)from, (int)to);
    }

    /* ATTACKSP 0xc348, ATTACKS 0xc410: pawn probes, then descending
     * non-pawn list (including promoted entries), retaining original list order.
     */
    /* Original: ATTACKSP, file offset 0xc348.
     * Purpose: Probe pawns then the ATTACKS (0xc410) descending piece list. */
    int attacks(const recoveredCore::Position *position, unsigned side, unsigned square) {
        if (!position || side > 1 || !recoveredCore::isBoardSquare((int)square))
            return 0;
        for (int fileOffset = -1; fileOffset <= 1; fileOffset += 2) {
            int sourceSquare = (int)square - kPawnSteps[side] + fileOffset;
            if (recoveredCore::isBoardSquare(sourceSquare) &&
                position->board[sourceSquare].piece == 6 &&
                position->board[sourceSquare].side == side)
                return 1;
        }
        for (int pieceIndex = position->lastNonpawn[side]; pieceIndex >= 0; --pieceIndex) {
            recoveredCore::PieceEntry entry = position->pieces[side][pieceIndex];
            if (entry.piece &&
                pieceAttacksGeometry(position, entry.piece, (int)side, entry.square, (int)square))
                return 1;
        }
        return 0;
    }

    namespace {
        /* PERFORMM 0x4f00 swaps all four bytes, including the saved list index.
         * PERFORMD 0x4f90 deliberately retains side/index for inverse PERFORMI.
         */
        /* Original: PERFORMM, file offset 0x4f00.
         * Purpose: Swap complete squares and update the moved piece-list entry. */
        void performMove(recoveredCore::Position *position, int to, int from) {
            recoveredCore::Square destination = position->board[to];
            position->board[to] = position->board[from];
            position->board[from] = destination;
            recoveredCore::Square moved = position->board[to];
            position->pieces[moved.side][moved.listIndex].square = (uint8_t)to;
        }
        /* Original: PERFORMD, file offset 0x4f90.
         * Purpose: Clear a captured piece while retaining side and list index. */
        void performDelete(recoveredCore::Position *position, int square) {
            recoveredCore::Square *captured = &position->board[square];
            captured->piece = 0;
            position->pieces[captured->side][captured->listIndex].piece = 0;
        }

        /* Native helper extracted from PERFORM (file offset 0x5130).
         * Purpose: Move the rook after PERFORM has moved the castling king. */
        void performCastle(recoveredCore::Position *position, BCMove move) {
            int rookTo = (move.to & 7) < 4 ? move.to + 1 : move.to - 1;
            int rookFrom = (move.to & 7) < 4 ? move.to - 2 : move.to + 1;
            performMove(position, rookTo, rookFrom);
        }

        /* Native helper extracted from PERFORM (file offset 0x5130).
         * Purpose: Replace the pawn in its existing piece-list slot, without rebuilding lists. */
        void performPromotion(recoveredCore::Position *position, BCMove move) {
            recoveredCore::Square *promoted = &position->board[move.to];
            promoted->piece = move.piece;
            position->pieces[promoted->side][promoted->listIndex].piece = move.piece;
            if (position->lastNonpawn[promoted->side] < promoted->listIndex)
                position->lastNonpawn[promoted->side] = promoted->listIndex;
        }

        /* Forward PERFORM 0x5130, GENCASTS 0x4eb2, PERFORMC 0x5062.
         * Undo uses a native caller-owned snapshot, not recovered TAKEBACK bookkeeping.
         */
        /* Original: PERFORM, file offset 0x5130.
         * Purpose: Apply captures, movement, castling, en passant, and promotion. */
        void perform(recoveredCore::Position *position, BCMove move) {
            if (move.captured)
                performDelete(position, move.to);
            performMove(position, move.to, move.from);
            if (!move.special)
                return;
            if (move.piece == 1) {
                performCastle(position, move);
            } else if (move.piece == 6) {
                performDelete(position, (move.from & 0x70) + (move.to & 7));
            } else {
                performPromotion(position, move);
            }
        }

        /* CHECK 0xc558 tests piece identity and prior move DESTINATIONS, not
         * geometric king check. STOREMOV 0x5634 shifts slots 1..104 to 0..103, then resets slot 0
         * to the zero-piece sentinel: 103 actual prior moves remain.
         */
        /* Original: CHECK, file offset 0xc558.
         * Purpose: Check castling piece identity and prior move destinations. */
        int castlePieceUnmoved(const BCGame *game, unsigned side, int square, int piece) {
            const recoveredCore::Square occupant = game->position.board[square];
            if (occupant.piece != piece || occupant.side != side)
                return 0;
            for (size_t historyIndex = game->historyCount; historyIndex > 0; --historyIndex)
                if (game->history[historyIndex - 1].to == square)
                    return 0;
            return 1;
        }
    } // namespace

    /* Original: CALCCAST, file offset 0xc4dc.
     * Purpose: Report king/rook identity and history rights without path tests. */
    unsigned castlingRights(const BCGame *game, unsigned side) {
        if (!game || side > 1)
            return 0;
        if (game->explicitCastlingRights & kExplicitCastling)
            return (game->explicitCastlingRights >> (side * 2)) & 3u;
        int homeRank = side ? 0x70 : 0;
        if (!castlePieceUnmoved(game, side, homeRank + 4, 1))
            return 0;
        return (unsigned)castlePieceUnmoved(game, side, homeRank, 3) |
               ((unsigned)castlePieceUnmoved(game, side, homeRank + 7, 3) << 1);
    }

    namespace {
        /* CALCCAST 0xc4dc / KILLMOVG 0xc8f4. Assembly 0xc996..0xc9c4
         * resolves decompiler parentheses: kingside OR b-file empty, then all three
         * king squares must be unattacked (including the queenside start square).
         */
        /* Original: CALCCAST, file offset 0xc4dc.
         * Purpose: Combine castling history with KILLMOVG (0xc8f4) square safety. */
        int castleAllowed(const BCGame *game, int to, int from) {
            const recoveredCore::Position *position = &game->position;
            int middle = (to + from) / 2;
            return (castlingRights(game, position->side) & (1u << (to > from))) &&
                   !position->board[to].piece && !position->board[middle].piece &&
                   (to > from || !position->board[to - 1].piece) &&
                   !attacks(position, position->opponent, from) &&
                   !attacks(position, position->opponent, to) &&
                   !attacks(position, position->opponent, middle);
        }
    } // namespace

    /* Original: KILLMOVG, file offset 0xc8f4.
     * Purpose: Revalidate cached/generated records before SEARCHLO. Pawn geometry
     * is deliberately not regenerated: original checks identity, target and, for
     * a two-step record, the midpoint. This is not a public chess-move validator. */
    int killerMoveValid(const BCGame *game, BCMove move) {
        if (!moveRecordValid(game, move))
            return 0;
        const recoveredCore::Position *position = &game->position;
        if (move.isCastle()) {
            if (!recoveredCore::isBoardSquare((move.to + move.from) / 2) ||
                (move.to <= move.from && !recoveredCore::isBoardSquare((int)move.to - 1)))
                return 0;
            return castleAllowed(game, move.to, move.from);
        }
        if (move.isEnPassant()) {
            if (!game->historyCount)
                return 0;
            BCMove last = game->history[game->historyCount - 1];
            return last.piece == 6 && abs((int)last.to - last.from) >= 32 &&
                   position->board[move.from].piece == 6 &&
                   position->board[move.from].side == position->side &&
                   (last.to + last.from) / 2 == move.to;
        }
        unsigned piece = move.special ? 6 : move.piece;
        if (position->board[move.from].piece != piece ||
            position->board[move.from].side != position->side ||
            position->board[move.to].piece != move.captured ||
            (move.captured && position->board[move.to].side != position->opponent))
            return 0;
        if (piece == 6) {
            int middle = (move.to + move.from) / 2;
            return abs((int)move.to - move.from) < 32 ||
                   (recoveredCore::isBoardSquare(middle) && !position->board[middle].piece);
        }
        return pieceAttacks(position, piece, position->side, move.from, move.to);
    }

    namespace {
        /* FUN 0xcc42: cap applies to pseudo moves BEFORE king-safety filtering. */
        /* Original: FUN_0000cc42, file offset 0xcc42.
         * Purpose: Append a pseudo move without exceeding the original 80-move cap. */
        void appendMove(BCMove moves[kMoveCapacity], size_t *count, BCMove move) {
            if (*count < kMoveCapacity)
                moves[(*count)++] = move;
        }
        /* Original: INITMOVG, file offset 0xcc66.
         * Purpose: Expand final-rank pawn moves into four promotion records. */
        void appendPawnMove(BCMove moves[kMoveCapacity], size_t *count, BCMove move) {
            if (move.to > 7 && move.to < 0x70)
                appendMove(moves, count, move);
            else { /* INITMOVG 0xcc66 / SEARCHSM 0x174ea */
                move.special = 1;
                for (move.piece = 2; move.piece < 6; ++move.piece)
                    appendMove(moves, count, move);
            }
        }

        /* Native INITMOVG extraction: visit targets in ascending list order, with pawn captures
         * first. */
        void generateCaptures(const recoveredCore::Position *position, BCMove moves[kMoveCapacity],
                              size_t *count) {
            for (int targetIndex = 1; targetIndex <= position->lastPiece[position->opponent];
                 ++targetIndex) {
                recoveredCore::PieceEntry target =
                    position->pieces[position->opponent][targetIndex];
                if (!target.piece)
                    continue;
                int pawnOrigin = target.square - kPawnSteps[position->side];
                for (int from = pawnOrigin - 1; from <= pawnOrigin + 1; from += 2) {
                    if (recoveredCore::isBoardSquare(from) && position->board[from].piece == 6 &&
                        position->board[from].side == position->side)
                        appendPawnMove(moves, count,
                                       BCMove{target.square, (uint16_t)from, 0, 6, target.piece});
                }
                for (int pieceIndex = position->lastNonpawn[position->side]; pieceIndex >= 0;
                     --pieceIndex) {
                    recoveredCore::PieceEntry entry = position->pieces[position->side][pieceIndex];
                    if (entry.piece && entry.piece != 6 &&
                        pieceAttacksGeometry(position, entry.piece, position->side, entry.square,
                                             target.square))
                        appendMove(
                            moves, count,
                            BCMove{target.square, entry.square, 0, entry.piece, target.piece});
                }
            }
        }

        /* Native INITMOVG extraction: kingside precedes queenside. */
        void generateCastles(const BCGame *game, BCMove moves[kMoveCapacity], size_t *count) {
            int homeRank = game->position.side ? 0x70 : 0;
            for (int wing = 1; wing >= 0; --wing) {
                int to = homeRank + (wing ? 6 : 2);
                int from = homeRank + 4;
                if (castleAllowed(game, to, from))
                    appendMove(moves, count, BCMove{(uint16_t)to, (uint16_t)from, 1, 1, 0});
            }
        }

        /* Native INITMOVG extraction: emit a single step (or promotions) before a double step. */
        void generateQuietPawnMoves(const recoveredCore::Position *position,
                                    recoveredCore::PieceEntry pawn, BCMove moves[kMoveCapacity],
                                    size_t *count) {
            int to = pawn.square + kPawnSteps[position->side];
            /* Native bounds guard: original assumes no pawns on final rank. */
            if (!recoveredCore::isBoardSquare(to) || position->board[to].piece)
                return;
            appendPawnMove(moves, count, BCMove{(uint16_t)to, pawn.square, 0, 6, 0});
            if (to > 7 && to < 0x70 && (pawn.square > 0x5f || pawn.square < 0x18)) {
                to += kPawnSteps[position->side];
                if (recoveredCore::isBoardSquare(to) && !position->board[to].piece)
                    appendMove(moves, count, BCMove{(uint16_t)to, pawn.square, 0, 6, 0});
            }
        }

        /* Native INITMOVG extraction: retain descending direction order and stop at occupied
         * squares. */
        void generateQuietPieceMoves(const recoveredCore::Position *position,
                                     recoveredCore::PieceEntry entry, BCMove moves[kMoveCapacity],
                                     size_t *count) {
            int firstDirection = entry.piece == 4 ? 4 : 0;
            int lastDirection = entry.piece == 3 ? 3 : 7;
            for (int direction = lastDirection; direction >= firstDirection; --direction) {
                int step = entry.piece == 5 ? kKnightSteps[direction] : kRaySteps[direction];
                for (int to = entry.square + step;
                     recoveredCore::isBoardSquare(to) && !position->board[to].piece; to += step) {
                    appendMove(moves, count, BCMove{(uint16_t)to, entry.square, 0, entry.piece, 0});
                    if (entry.piece == 1 || entry.piece == 5)
                        break;
                }
            }
        }

        /* Native INITMOVG extraction: pawns and other pieces share descending piece-list order. */
        void generateQuietMoves(const recoveredCore::Position *position,
                                BCMove moves[kMoveCapacity], size_t *count) {
            for (int pieceIndex = position->lastPiece[position->side]; pieceIndex >= 0;
                 --pieceIndex) {
                recoveredCore::PieceEntry entry = position->pieces[position->side][pieceIndex];
                if (!entry.piece)
                    continue;
                if (entry.piece == 6) {
                    generateQuietPawnMoves(position, entry, moves, count);
                } else {
                    generateQuietPieceMoves(position, entry, moves, count);
                }
            }
        }

        /* Native INITMOVG extraction: probe the adjacent files after a double pawn move. */
        void generateEnPassant(const BCGame *game, BCMove moves[kMoveCapacity], size_t *count) {
            if (!game->historyCount)
                return;
            BCMove last = game->history[game->historyCount - 1];
            if (last.piece != 6 || abs((int)last.to - last.from) < 32)
                return;
            const recoveredCore::Position *position = &game->position;
            for (int from = last.to - 1; from <= last.to + 1; from += 2) {
                if (recoveredCore::isBoardSquare(from) && position->board[from].piece == 6 &&
                    position->board[from].side == position->side)
                    appendMove(
                        moves, count,
                        BCMove{(uint16_t)((last.to + last.from) / 2), (uint16_t)from, 1, 6, 0});
            }
        }
    } // namespace

    /* INITMOVG 0xcc9e, 0xceac, 0xd0ea, same ordering and cap. */
    /* Original: INITMOVG, file offset 0xcc9e.
     * Purpose: Generate captures, quiet moves, and special moves in original order; also 0xceac and
     * 0xd0ea. */
    size_t pseudoMoves(const BCGame *game, BCMove moves[kMoveCapacity]) {
        size_t count = 0;
        generateCaptures(&game->position, moves, &count);
        generateCastles(game, moves, &count);
        generateQuietMoves(&game->position, moves, &count);
        generateEnPassant(game, moves, &count);
        return count;
    }

    /* Native helper (no direct original address).
     * Purpose: Clear native history and invoke RESETGAM (file offset 0x5724). */
    void init(BCGame *game) {
        memset(game, 0, sizeof *game);
        recoveredCore::resetBoard(&game->position);
    }

    /* Native helper (no direct original address).
     * Purpose: Probe the current king through ATTACKS (file offset 0xc410). */
    int inCheck(const BCGame *game) {
        return attacks(&game->position, game->position.opponent,
                       game->position.pieces[game->position.side][0].square);
    }

    /* Original: ILLEGALM, file offset 0x6312.
     * Purpose: Filter candidates by applying each move and checking its own king. */
    size_t legalMoves(const BCGame *game, BCMove out[kMoveCapacity]) {
        BCMove candidates[kMoveCapacity];
        size_t candidateCount = pseudoMoves(game, candidates);
        size_t count = 0;
        for (size_t candidateIndex = 0; candidateIndex < candidateCount; ++candidateIndex) {
            recoveredCore::Position trial = game->position;
            perform(&trial, candidates[candidateIndex]);
            /* ILLEGALM 0x6312: PERFORM followed by ATTACKS on own king. */
            if (!attacks(&trial, trial.opponent, trial.pieces[trial.side][0].square))
                out[count++] = candidates[candidateIndex];
        }
        return count;
    }

    namespace {
        /* Native helper combining MAKEMOVE 0x6290 and STOREMOV 0x5634.
         * Purpose: Switch sides; only committed moves run the original history-window shift. */
        void finishMove(BCGame *game, BCMove move, int committed) {
            uint8_t movingSide = game->position.side;
            if (game->explicitCastlingRights & kExplicitCastling) {
                unsigned home = movingSide ? 0x70 : 0;
                unsigned opponentHome = home ^ 0x70;
                unsigned lost = 0;
                if (move.from == home + 4)
                    lost |= 3u << (movingSide * 2);
                if (move.from == home || move.from == home + 7)
                    lost |= 1u << (movingSide * 2 + (move.from != home));
                if (move.to == opponentHome || move.to == opponentHome + 7)
                    lost |= 1u << (game->position.opponent * 2 + (move.to != opponentHome));
                game->explicitCastlingRights &= ~lost;
            }
            game->position.side = game->position.opponent;
            game->position.opponent = movingSide;
            if (committed && game->historyCount == kHistoryCapacity) {
                memmove(game->history, game->history + 1, (kHistoryCapacity - 1) * sizeof move);
                --game->historyCount;
            }
            game->history[game->historyCount++] = move;
        }

        /* Native SEARCH adapter: PERFORM 0x5130, ILLEGALM 0x6312, MAKEMOVE 0x6290.
         * Purpose: Apply a trusted candidate transactionally; hypothetical history must
         * remain intact so CHECK 0xc558 can scan every root and search destination. */
        int applySearchMove(BCGame *game, BCMove move, int committed) {
            if (!moveRecordValid(game, move))
                return 0;
            if (game->historyCount > (committed ? kHistoryCapacity : kSearchHistoryCapacity - 1))
                return 0;
            recoveredCore::Position previousPosition = game->position;
            perform(&game->position, move);
            if (inCheck(game)) {
                game->position = previousPosition;
                return 0;
            }
            finishMove(game, move, committed);
            return 1;
        }
    } // namespace

    /* Native helper (no direct original address); related SEARCHLO at 0x168d0.
     * Purpose: Apply one hypothetical move without shifting the root history window. */
    int searchApply(BCGame *game, BCMove move) {
        return applySearchMove(game, move, 0);
    }

    /* Native helper (no direct original address); related STOREMOV at 0x5634.
     * Purpose: Commit a trusted computer result with the same history cap as human moves. */
    int commitSearchMove(BCGame *game, BCMove move) {
        return applySearchMove(game, move, 1);
    }

    /* Native helper (no direct original address).
     * Purpose: Validate a move, save native undo state, and apply MAKEMOVE (0x6290) side switching.
     */
    int apply(BCGame *game, BCMove move, BCGame *undoSnapshot) {
        if (!game || game->historyCount > kHistoryCapacity)
            return 0;
        BCMove legalCandidates[kMoveCapacity];
        size_t candidateCount = legalMoves(game, legalCandidates);
        for (size_t candidateIndex = 0; candidateIndex < candidateCount; ++candidateIndex) {
            BCMove candidate = legalCandidates[candidateIndex];
            if (candidate.to != move.to || candidate.from != move.from ||
                candidate.special != move.special || candidate.piece != move.piece ||
                candidate.captured != move.captured)
                continue;
            if (undoSnapshot && undoSnapshot != game)
                *undoSnapshot = *game;
            perform(&game->position, candidate);
            finishMove(game, candidate, 1);
            return 1;
        }
        return 0;
    }

    /* Native helper (no direct original address).
     * Purpose: Restore the caller-owned snapshot; replaces original TAKEBACK bookkeeping. */
    void undo(BCGame *game, const BCGame *snapshot) {
        *game = *snapshot;
    }

} // namespace game
