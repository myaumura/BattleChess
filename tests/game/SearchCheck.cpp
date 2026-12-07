#include "Search.h"
#include "Evaluation.h"
#include "SetupBoard.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Native validation (no original entrypoint): request a host cancellation. */
static int cancel(void *context) {
    (void)context;
    return -1;
}
/* Native validation (no original entrypoint): force the best evaluated root move. */
static int forceMove(void *context) {
    (void)context;
    return 1;
}
/* Native validation (no original entrypoint): expire after the initial clock read. */
static uint64_t expiredClock(void *context) {
    unsigned *reads = static_cast<unsigned *>(context);
    return (*reads)++ ? 10000 : 0;
}
/* Native validation (no original entrypoint): set a deterministic terminal board. */
static void terminalBoard(game::BCGame *game, unsigned king_square) {
    memset(game, 0, sizeof(*game));
    game->position.side = 1;
    game->position.opponent = 0;
    recoveredCore::insertPiece(&game->position, 1, 1, 0x77);
    recoveredCore::insertPiece(&game->position, 1, 0, 0x55);
    recoveredCore::insertPiece(&game->position, 2, 0, king_square);
    recoveredCore::calculatePieceLists(&game->position);
}
/* Native validation (no original entrypoint): exercise original root RNG count,
 * legal output, preserved state, deterministic iterations and terminal scores. */
int main(void) {
    game::BCGame game;
    game::init(&game);
    game::BCGame before = game;
    search::BCSearchLimits limits{};
    limits.maxDepth = 1;
    search::BCSearchResult first, repeated;
    uint32_t seed = 1, expected_seed = 1;
    assert(search::find(&game, &limits, &seed, &first));
    assert(first.hasMove && !first.cancelled && first.depth == 1);
    assert(!memcmp(&game, &before, sizeof(game)));
    /* SLBU 0x1730a..0x17342 draws exactly once per legal root candidate. */
    for (unsigned i = 0; i < 20; ++i)
        expected_seed = expected_seed * 0x41c64e6du + 0x3039u;
    assert(seed == expected_seed);
    uint32_t repeat_seed = 1;
    assert(search::find(&game, &limits, &repeat_seed, &repeated));
    assert(!memcmp(&first, &repeated, sizeof(first)) && seed == repeat_seed);
    assert(game::apply(&game, first.move, nullptr));
    game = before;
    limits.maxDepth = 2;
    seed = 1;
    assert(search::find(&game, &limits, &seed, &first));
    assert(first.hasMove && first.depth == 2 && !first.interrupted);
    assert(game::apply(&game, first.move, nullptr));
    game = before;
    limits.poll = cancel;
    assert(search::find(&game, &limits, &seed, &first));
    assert(first.cancelled && first.interrupted);
    assert(!memcmp(&game, &before, sizeof(game)));
    limits.poll = forceMove;
    assert(search::find(&game, &limits, &seed, &first));
    assert(first.hasMove && first.interrupted && !first.cancelled);
    search::BCSearchSession session = {};
    session.pawns[24].files[0] = 0x55;
    limits.session = &session;
    assert(search::find(&game, &limits, &seed, &first));
    assert(session.pawns[24].files[0] == 0x55);
    limits.session = nullptr;
    limits.poll = nullptr;
    unsigned clock_reads = 0;
    limits.milliseconds = expiredClock;
    limits.context = &clock_reads;
    limits.seconds = 3;
    limits.maxDepth = 23;
    seed = 1;
    assert(search::find(&game, &limits, &seed, &first));
    assert(first.depth == 1 && first.hasMove && seed == expected_seed);
    limits.milliseconds = nullptr;
    limits.context = nullptr;
    limits.maxDepth = 2;
    terminalBoard(&game, 0x66);
    assert(search::find(&game, &limits, &seed, &first));
    assert(!first.hasMove && first.score == -32000);
    terminalBoard(&game, 0x56);
    assert(search::find(&game, &limits, &seed, &first));
    assert(!first.hasMove && first.score == 0);
    puts("Original search control checks passed");
}
