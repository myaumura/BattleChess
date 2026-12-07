// Recovered from Macintosh Battle Chess (1991).
// Select moves using the recovered search and evaluation routines.

#include "Search.h"
#include "SearchMoves.h"
#include "Evaluation.h"
#include "Adjudication.h"
#include <stdlib.h>
#include <string.h>

namespace search {
    namespace {
        /* Original SEARCH frame, file offset 0x163f2: named fields follow offsets
         * 00..1e; childLine is the 0xc0-byte array at 20. Native pointers need not
         * reproduce the 68k frame's byte layout. */
        struct SearchFrame {
            int16_t alpha, beta, depth, followsPv, previousStatic, previousResult;
            game::BCMove *variation;
            int16_t quiescent, best, nextDepth, nextFollowsPv;
            int16_t moveScore, result, research;
            uint8_t phase;
            game::BCMove childLine[24];
        };
        struct Search {
            game::BCGame game;
            evaluation::BCEvaluation evaluation;
            evaluation::BCPawnState pawns[25];
            SearchFrame frames[24];
            game::BCMove killers[24][2], line[24], variation[24];
            game::BCMove history[game::kHistoryCapacity + 24];
            size_t rootHistoryCount;
            int16_t check[25], advancedPawn[26];
            unsigned ply, depth, rootMoves;
            int16_t rootScore, baseline, lowerBound;
            int interrupted, cancelled;
            uint32_t randomState;
            uint64_t candidates, started;
            const BCSearchLimits *limits;
        };

        /* Original EQMOVE, file offset 0x4c4c: compare the complete eight-byte move. */
        int equalMove(game::BCMove a, game::BCMove b) {
            return a.to == b.to && a.from == b.from && a.special == b.special &&
                   a.piece == b.piece && a.captured == b.captured;
        }
        /* Original FIFTYMOV, file offset 0xc670: include hypothetical search moves
         * without losing the oldest entries from the original 103-move history. */
        int fiftyMoves(const Search *search) {
            size_t count = search->rootHistoryCount + search->ply + 1;
            int result = 0;
            while (count && adjudication::repeatMove(search->history[--count]))
                ++result;
            return result;
        }
        /* Original REPETITI, file offset 0xc6bc: the same move-chain traversal as
         * Adjudication.cpp, over original history plus search slots 104..127. */
        int repetitions(const Search *search, int searchOnly) {
            const game::BCMove *history = search->history;
            int repeats = 1, end = (int)search->rootHistoryCount + (int)search->ply + 1;
            int boundary = end - 4, lower = end;
            while (lower > 0 && (!searchOnly || boundary < lower) &&
                   adjudication::repeatMove(history[lower - 1]))
                --lower;
            if (boundary < lower)
                return repeats;
            int current = end;
            for (;;) {
                --current;
                unsigned destination = history[current].to;
                int earlier = current;
                unsigned source = history[current].from;
                for (int later = current + 2; later < end; later += 2)
                    if (history[later].from == destination)
                        goto nextPiece;
                do {
                    if (earlier - 2 < lower)
                        return repeats;
                    earlier -= 2;
                    if (source == history[earlier].to)
                        source = history[earlier].from;
                } while (source != destination || boundary + 1 < earlier);
                if (earlier < boundary) {
                    boundary = earlier;
                    if ((end - boundary) & 1) {
                        if (boundary == lower)
                            return repeats;
                        --boundary;
                    }
                    current = end;
                }
            nextPiece:
                if (current <= boundary) {
                    ++repeats;
                    if (boundary - 2 < lower)
                        return repeats;
                    end = boundary;
                    boundary -= 2;
                    current = end;
                }
            }
        }
        /* Original stop gate, file offset 0x16246, with native monotonic clock.
         * Explicit host cancellation replaces processing Macintosh menu commands. */
        int budgetExpired(Search *search) {
            const BCSearchLimits *limits = search->limits;
            return limits->milliseconds && limits->seconds > 0 &&
                   limits->milliseconds(limits->context) - search->started >=
                       (uint64_t)limits->seconds * 1000;
        }
        /* Original SEARCHLO event checks, file offsets 0x16b28..0x16bd6: preserve
         * the first iteration's timeout exemption; explicit native cancel is immediate. */
        void pollHost(Search *search) {
            int command = search->limits->poll ? search->limits->poll(search->limits->context) : 0;
            if (command < 0) {
                search->cancelled = search->interrupted = 1;
                return;
            }
            if (command > 0 || (search->depth >= 2 && budgetExpired(search)))
                search->interrupted = 1;
        }
        /* Original SLBUC, file offset 0x16e4c: retain a rejected static score as best. */
        int staticCutoff(SearchFrame *frame, int16_t score) {
            if (score > frame->alpha)
                return 0;
            if (frame->best < score)
                frame->best = score;
            return 1;
        }
        /* Original SEARCHUP, file offset 0x16c86: keep the two original killer slots,
         * excluding a move that recaptures on the previous move's destination. */
        void updateKillers(Search *search, game::BCMove move) {
            game::BCMove previous =
                search->ply
                    ? search->line[search->ply - 1]
                    : (search->rootHistoryCount ? search->history[search->rootHistoryCount - 1]
                                                : game::BCMove{});
            game::BCMove *killers = search->killers[search->ply];
            if (!move.piece || (previous.piece && move.to == previous.to))
                return;
            if (killers[0].piece && !equalMove(move, killers[1])) {
                if (!equalMove(move, killers[0]))
                    killers[1] = move;
                return;
            }
            killers[1] = killers[0];
            killers[0] = move;
        }
        /* Original unnamed PV update, file offset 0x17482: copy the child line and
         * current move, retaining the mate-search root bound replacement. */
        void updateVariation(Search *search, SearchFrame *frame, game::BCMove move) {
            memcpy(frame->variation, frame->childLine, sizeof(frame->childLine));
            frame->variation[search->ply] = move;
            if (!search->ply) {
                search->rootScore = frame->best;
                if (search->limits->mateSearch)
                    frame->best = search->lowerBound;
            }
        }
        /* Original SLBDG, file offset 0x1738e: repetition cutoffs and the root-score
         * bias for reversible-move and repeated-position sequences. */
        int drawGate(Search *search, SearchFrame *frame) {
            if (search->ply == 1) {
                int fifty = fiftyMoves(search), repeated = repetitions(search, 0);
                if (repeated > 2) {
                    frame->result = 0;
                    return 1;
                }
                int weight = fifty >= 96 ? 3 : repeated >= 2 ? 2 : fifty > 19 ? 1 : 0;
                int adjustment = (search->baseline / 4) * weight;
                frame->moveScore = (int16_t)(frame->moveScore + adjustment);
                frame->result = (int16_t)(frame->result + adjustment);
            }
            if (search->ply > 2 && repetitions(search, 1) > 1) {
                frame->result = 0;
                return 1;
            }
            return 0;
        }

        int16_t searchNode(Search *, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t,
                           game::BCMove *);
        /* Original SLBU, file offset 0x16e8e: selective static pruning, extensions,
         * legality and root-only random perturbation, before recursive SEARCH. */
        int prepareMove(Search *search, SearchFrame *frame, game::BCMove move) {
            unsigned ply = search->ply;
            recoveredCore::Position *position = &search->game.position;
            unsigned side = position->side, opponent = position->opponent;
            frame->nextDepth = (int16_t)(frame->depth - 1);
            if (!search->limits->mateSearch) {
                if (search->depth < 2 && frame->quiescent && ply >= 2 &&
                    move.from != search->line[ply - 2].to && frame->phase != 1 &&
                    move.piece <= move.captured)
                    return 0;
                frame->moveScore =
                    (int16_t)(evaluation::delta(&search->evaluation, &search->pawns[ply + 1],
                                                &search->pawns[ply], side, move,
                                                search->rootScore) -
                              frame->previousStatic);
                search->check[ply + 1] = (int16_t)game::pieceAttacks(
                    position, move.piece, side, move.to, position->pieces[opponent][0].square);
                if (search->check[ply + 1])
                    frame->nextDepth = frame->depth;
                search->advancedPawn[ply + 2] = search->advancedPawn[ply];
                if (move.piece == 6 && (move.to > 95 || move.to < 24)) {
                    search->advancedPawn[ply + 2] = (int16_t)move.to;
                    frame->nextDepth = frame->depth;
                }
                if (ply && !search->check[ply + 1] && frame->nextDepth < 1 &&
                    staticCutoff(frame, frame->moveScore))
                    return 0;
            }
            if (!game::searchApply(&search->game, move))
                return 0;
            search->history[search->rootHistoryCount + ply] = move;
            if (search->limits->mateSearch) {
                if (!ply)
                    ++search->rootMoves;
                search->check[ply + 1] = 0;
                search->advancedPawn[ply + 2] = -1;
                frame->moveScore = frame->result = 0;
                if (frame->nextDepth < 1) {
                    if (!frame->nextDepth)
                        search->check[ply + 1] = (int16_t)game::inCheck(&search->game);
                    if (!search->check[ply + 1] && staticCutoff(frame, frame->moveScore))
                        return 0;
                }
            } else {
                int pawn = search->advancedPawn[ply + 2];
                if (pawn >= 0 && (search->game.position.board[pawn].side != side ||
                                  search->game.position.board[pawn].piece != 6))
                    search->advancedPawn[ply + 2] = -1;
                if (!ply) {
                    ++search->rootMoves;
                    search->randomState = search->randomState * 0x41c64e6du + 0x3039u;
                    frame->moveScore =
                        (int16_t)(frame->moveScore + ((search->randomState >> 16) & 7));
                }
                frame->result = frame->moveScore;
            }
            return 1;
        }
        /* Original SEARCHLO, file offset 0x168d0, including SLBGB at 0x16d82:
         * skip duplicate phases, search the selected window and re-search improvements. */
        int visitMove(void *context, game::BCMove move) {
            Search *search = static_cast<Search *>(context);
            unsigned ply = search->ply;
            SearchFrame *frame = &search->frames[ply];
            ++search->candidates;
            if (frame->phase) {
                if (equalMove(move, frame->variation[ply]))
                    return 0;
                if (!frame->quiescent && frame->phase != 2)
                    for (unsigned i = 0; i < 2; ++i)
                        if (equalMove(move, search->killers[ply][i]))
                            return 0;
            }
            search->line[ply] = move;
            if (ply < 23) {
                frame->childLine[ply + 1] = game::BCMove{};
                if (!frame->phase)
                    memcpy(frame->childLine, frame->variation, sizeof(frame->childLine));
            }
            frame->nextFollowsPv = frame->research = 0;
            if (frame->followsPv) {
                if (!frame->phase)
                    frame->nextFollowsPv = ply < 23 && frame->variation[ply + 1].piece != 0;
                else
                    frame->research = frame->alpha <= frame->best;
            }
            game::BCGame snapshot = search->game;
            for (;;) {
                if (!prepareMove(search, frame, move)) {
                    search->game = snapshot;
                    return 0;
                }
                if ((!search->limits->mateSearch || search->check[ply + 1] ||
                     frame->nextDepth > 0) &&
                    !drawGate(search, frame) && ply < 23) {
                    ++search->ply;
                    int16_t lower = (int16_t)(frame->research ? -1 - frame->alpha : -frame->beta);
                    frame->result = (int16_t)-searchNode(
                        search, lower, (int16_t)-frame->alpha, frame->nextDepth,
                        frame->nextFollowsPv, frame->moveScore, frame->result, frame->childLine);
                    --search->ply;
                }
                search->game = snapshot;
                if (search->interrupted)
                    return 1;
                pollHost(search);
                if (frame->best < frame->result)
                    frame->best = frame->result;
                if (equalMove(frame->variation[ply], move))
                    updateVariation(search, frame, move);
                if (frame->best <= frame->alpha)
                    return search->interrupted;
                updateVariation(search, frame, move);
                if (frame->best >= frame->beta)
                    return 1;
                if (frame->depth > 1 && frame->followsPv && !frame->research) {
                    int score = frame->best + 4;
                    frame->best = (int16_t)(score < frame->beta - 1 ? score : frame->beta - 1);
                }
                frame->alpha = frame->best;
                if (!frame->research || search->interrupted)
                    return search->interrupted;
                frame->research = 0;
            }
        }
        /* Original SEARCHSE, file offset 0x16592: retain all seven generation phases
         * and their original list directions instead of sorting generic legal moves. */
        void searchSequence(Search *search) {
            unsigned ply = search->ply;
            SearchFrame *frame = &search->frames[ply];
            recoveredCore::Position *position = &search->game.position;
            game::BCMove previous =
                ply ? search->line[ply - 1]
                    : (search->rootHistoryCount ? search->history[search->rootHistoryCount - 1]
                                                : game::BCMove{});
            if (frame->variation[ply].piece) {
                frame->phase = 0;
                if (visitMove(search, frame->variation[ply]))
                    return;
            }
            if (previous.piece && previous.piece != 1) {
                frame->phase = 1;
                if (searchMoves::capturesTo(&search->game, previous.to, visitMove, search))
                    return;
            }
            frame->phase = 2;
            if (!frame->quiescent)
                for (unsigned i = 0; i < 2; ++i) {
                    game::BCMove move = search->killers[ply][i];
                    if (move.piece && game::killerMoveValid(&search->game, move) &&
                        visitMove(search, move))
                        return;
                }
            frame->phase = 3;
            for (int i = 1; i <= position->lastPiece[position->opponent]; ++i) {
                recoveredCore::PieceEntry piece = position->pieces[position->opponent][i];
                if (piece.piece && (piece.square != previous.to || !previous.piece) &&
                    searchMoves::capturesTo(&search->game, piece.square, visitMove, search))
                    return;
            }
            int pawn = search->advancedPawn[ply];
            if (frame->quiescent && pawn >= 0 && position->board[pawn].side == position->side &&
                position->board[pawn].piece == 6 &&
                searchMoves::quietFrom(&search->game, (unsigned)pawn, visitMove, search))
                return;
            if (!frame->quiescent) {
                if (searchMoves::castles(&search->game, visitMove, search))
                    return;
                for (int i = position->lastPiece[position->side]; i >= 0; --i) {
                    recoveredCore::PieceEntry piece = position->pieces[position->side][i];
                    if (piece.piece &&
                        searchMoves::quietFrom(&search->game, piece.square, visitMove, search))
                        return;
                }
            }
            searchMoves::enPassant(&search->game, visitMove, search);
        }
        /* Original SEARCH, file offset 0x163f2: stand-pat, mate/stalemate scores,
         * selective generation and killer update; original depth ceiling is 24 plies. */
        int16_t searchNode(Search *search, int16_t alpha, int16_t beta, int16_t depth,
                           int16_t followsPv, int16_t previousStatic, int16_t previousResult,
                           game::BCMove *variation) {
            unsigned ply = search->ply;
            SearchFrame *frame = &search->frames[ply];
            if (ply)
                *frame = search->frames[ply - 1];
            frame->alpha = alpha;
            frame->beta = beta;
            frame->depth = depth;
            frame->followsPv = followsPv;
            frame->previousStatic = previousStatic;
            frame->previousResult = previousResult;
            frame->variation = variation;
            frame->quiescent = depth <= 0 && !search->check[ply];
            int16_t mate = (int16_t)(-32000 + (int)ply * 128);
            frame->best = frame->quiescent ? (int16_t)-previousResult : mate;
            if (frame->quiescent && frame->alpha < frame->best) {
                frame->alpha = frame->best;
                if (frame->best >= frame->beta)
                    return frame->best;
            }
            searchSequence(search);
            if (!search->interrupted) {
                if (frame->best == mate && !game::inCheck(&search->game))
                    frame->best = 0;
                else
                    updateKillers(search, variation[ply]);
            }
            return frame->best;
        }
        /* Original CALLSEAR, file offset 0x16376: search the current root depth and
         * keep a terminal score when the root produced no legal candidates. */
        int16_t callSearch(Search *search, int16_t alpha, int16_t beta) {
            search->rootMoves = 0;
            int16_t initial = (int16_t)-search->evaluation.rootScore;
            int16_t score =
                searchNode(search, alpha, beta, (int16_t)search->depth,
                           search->variation[0].piece != 0, initial, initial, search->variation);
            if (!search->rootMoves)
                search->rootScore = score;
            return score;
        }
    } // namespace

    /* Original FINDMOVE/CLEARKIL, file offsets 0x160b4/0x16280: fixed-root
     * evaluation, iterative aspiration windows, mate-depth steps and stop tests.
     * Native adaptation returns the result instead of entering the Macintosh UI wait loop. */
    int find(const game::BCGame *game, const BCSearchLimits *limits, uint32_t *randomState,
             BCSearchResult *result) {
        if (!game || !limits || !randomState || !result || !limits->maxDepth ||
            limits->maxDepth > 23 || game->historyCount > game::kHistoryCapacity)
            return 0;
        Search search = {};
        search.game = *game;
        search.limits = limits;
        search.randomState = *randomState;
        search.rootHistoryCount = game->historyCount;
        memcpy(search.history, game->history, game->historyCount * sizeof(game::BCMove));
        search.started = limits->milliseconds ? limits->milliseconds(limits->context) : 0;
        evaluation::init(&search.evaluation, game, game->position.side);
        if (limits->session)
            memcpy(search.pawns, limits->session->pawns, sizeof(search.pawns));
        search.pawns[0] = search.evaluation.rootPawns;
        search.rootScore = search.evaluation.rootScore;
        search.lowerBound = 32767;
        search.advancedPawn[0] = search.advancedPawn[1] = -1;
        for (unsigned side = 0; side < 2; ++side)
            for (unsigned square = side ? 16 : 96; square < (side ? 24u : 104u); ++square)
                if (game->position.board[square].piece == 6 &&
                    game->position.board[square].side == side)
                    search.advancedPawn[side == game->position.side ? 0 : 1] = (int16_t)square;
        do {
            if (search.depth < 2)
                search.baseline = search.rootScore;
            int16_t nextBound = (int16_t)(search.rootScore - 128);
            if (search.lowerBound > nextBound)
                search.lowerBound = nextBound;
            if (limits->mateSearch) {
                search.lowerBound = 0x6000;
                if (search.depth)
                    ++search.depth;
            }
            ++search.depth;
            int16_t score = callSearch(&search, search.lowerBound, 0x7f00);
            if (score <= search.lowerBound && !search.interrupted && !limits->mateSearch &&
                search.rootMoves) {
                search.rootScore = search.lowerBound;
                callSearch(&search, (int16_t)0x8100, (int16_t)(search.lowerBound - 8));
                search.rootMoves = 2;
            }
        } while (!search.interrupted && search.depth < limits->maxDepth && search.rootMoves > 1 &&
                 abs(search.rootScore) < 0x7080 && !budgetExpired(&search));
        if (limits->session)
            memcpy(limits->session->pawns, search.pawns, sizeof(search.pawns));
        *randomState = search.randomState;
        *result = BCSearchResult{};
        result->move = search.variation[0];
        memcpy(result->variation, search.variation, sizeof(result->variation));
        result->score = search.rootScore;
        result->depth = search.depth;
        result->candidates = search.candidates;
        result->hasMove = result->move.piece != 0;
        result->cancelled = search.cancelled;
        result->interrupted = search.interrupted;
        return 1;
    }

} // namespace search
