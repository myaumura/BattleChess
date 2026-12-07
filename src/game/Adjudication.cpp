// Recovered from Macintosh Battle Chess (1991).
// Evaluate game endings, repetition, the fifty-move rule, and computer resignation.

#include "Adjudication.h"
#include <array>

/* Original: REPEATMO, file offset 0xc60c.
 * Purpose: Identify moves that do not break the original repetition chain. */
bool adjudication::repeatMove(game::BCMove move) {
    return !move.special && !move.captured && move.piece != 6 && move.piece != 0;
}

namespace {
    /* Native helper extracted from REPETITI (file offset 0xc6bc).
     * Purpose: Skip tracing a piece that moves again on a later same-side ply. */
    bool pieceMovedLater(const game::BCMove *history, int current, int end) {
        unsigned destination = history[current].to;
        for (int later = current + 2; later < end; later += 2) {
            if (history[later].from == destination) {
                return true;
            }
        }
        return false;
    }

    /* Native helper extracted from REPETITI (file offset 0xc6bc).
     * Purpose: Trace a piece back to the candidate cycle, or return -1 at the history barrier. */
    int findPieceCycle(const game::BCMove *history, int current, int historyStart,
                       int candidateStart) {
        unsigned destination = history[current].to;
        unsigned source = history[current].from;
        int earlier = current;
        do {
            if (earlier - 2 < historyStart) {
                return -1;
            }
            earlier -= 2;
            if (source == history[earlier].to) {
                source = history[earlier].from;
            }
        } while (source != destination || candidateStart + 1 < earlier);
        return earlier;
    }

} // namespace

namespace adjudication {

    /* Original: FIFTYMOV, file offset 0xc670.
     * Purpose: Count consecutive reversible moves in retained history. */
    int fiftyMoves(const game::BCGame &game) {
        int count = 0;
        for (auto i = game.historyCount; i && repeatMove(game.history[i - 1]); --i) {
            ++count;
        }
        return count;
    }

    /* Original: REPETITI, file offset 0xc6bc.
     * Purpose: Count repeated move chains with the original boundary rules.
     * C6BC..C8EA: the current slot is history[count-1]; historyStart == 0 represents
     * the zero-piece sentinel. Keep the move-chain test, not a position/rights hash. */
    int repetitions(const game::BCGame &game, bool searchOnly) {
        const game::BCMove *history = game.history;
        int repeats = 1;
        int intervalEnd = static_cast<int>(game.historyCount);
        int candidateStart = intervalEnd - 4;
        int historyStart = intervalEnd;
        while (historyStart > 0 && (!searchOnly || candidateStart < historyStart) &&
               repeatMove(history[historyStart - 1])) {
            --historyStart;
        }
        if (candidateStart < historyStart) {
            return repeats;
        }
        int current = intervalEnd;
        for (;;) {
            --current;
            if (!pieceMovedLater(history, current, intervalEnd)) {
                int earlier = findPieceCycle(history, current, historyStart, candidateStart);
                if (earlier < 0) {
                    return repeats;
                }
                if (earlier < candidateStart) {
                    candidateStart = earlier;
                    if ((intervalEnd - candidateStart) & 1) {
                        if (candidateStart == historyStart) {
                            return repeats;
                        }
                        --candidateStart;
                    }
                    current = intervalEnd;
                }
            }
            if (current <= candidateStart) {
                ++repeats;
                if (candidateStart - 2 < historyStart) {
                    return repeats;
                }
                intervalEnd = candidateStart;
                candidateStart -= 2;
                current = intervalEnd;
            }
        }
    }

    /* Native helper (no direct original address).
     * Purpose: Classify legal-move availability and check; combines FUN_00007128 (file offset
     * 0x7128) and DOCHECKM (0x716a). */
    Outcome adjudicate(const game::BCGame &game) {
        std::array<game::BCMove, game::kMoveCapacity> moves;
        bool inCheck = game::inCheck(&game);
        if (!game::legalMoves(&game, moves.data())) {
            return inCheck ? Outcome::checkmate : Outcome::stalemate;
        }
        return inCheck ? Outcome::check : Outcome::ongoing;
    }

    /* Original: RETURNAN, file offset 0x5c38.
     * Purpose: Apply its equal-player-mode resignation gate after a computer move. */
    unsigned computerResignation(const game::BCGame &game, int totalPlies, int score) {
        if (totalPlies < 120 && fiftyMoves(game) < 100 && repetitions(game, false) < 3 &&
            score > -0x880) {
            return 0;
        }
        return game.position.side == 0 ? 0x282 : 0x2a0;
    }

    /* Native helper (no direct original address).
     * Purpose: Resolve recovered ending-message offsets to text; see ENDINGS_EVIDENCE.md. */
    const char *endingMessage(unsigned messageOffset) {
        switch (messageOffset) {
        case 0x282:
            return "Black resigns";
        case 0x2a0:
            return "White resigns";
        case 0x458:
            return "Check and mate.";
        case 0x468:
            return "Stalemate. How boring!";
        default:
            return "";
        }
    }

} // namespace adjudication
