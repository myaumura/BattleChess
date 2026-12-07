// Recovered from Macintosh Battle Chess (1991).
// Evaluate game endings, repetition, the fifty-move rule, and computer resignation.

#ifndef BC_ADJUDICATION_H
#define BC_ADJUDICATION_H

#include "Game.h"

namespace adjudication {
    /* REPEATMO: special moves, captures, pawns and zero-piece sentinels break a chain. */
    bool repeatMove(game::BCMove move);

    /* Original move-history rules, not FIDE position hashing or automatic draws. */

    /* FIFTYMOV: count reversible plies at the end of the retained history window. */
    int fiftyMoves(const game::BCGame &game);

    /* REPETITI: count move-chain repetitions, including the current interval.
     * searchOnly limits the initial reversible scan to four plies. */
    int repetitions(const game::BCGame &game, bool searchOnly);

    /* Legal-move availability and check state; repetition is handled separately. */
    enum class Outcome {
        ongoing,
        check,
        checkmate,
        stalemate,
    };

    /* Classify the side to move without mutating the game. */
    Outcome adjudicate(const game::BCGame &game);

    /* RETURNAN: call only for computer results with equal player modes, after move.
     * totalPlies is A5-0x5438, including moves no longer in the history window.
     * Returns original message offset, or zero. */
    unsigned computerResignation(const game::BCGame &game, int totalPlies, int score);

    /* Resolve a recovered message offset; unknown offsets return an empty string. */
    const char *endingMessage(unsigned messageOffset);

} // namespace adjudication

#endif
