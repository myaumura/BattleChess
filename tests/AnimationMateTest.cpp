#include "../lib/AnimationPlan.h"
#include <assert.h>
#include <stdio.h>
// Native validation (no original entrypoint): Apply a selected legal move while checking that it
// exists.
static void move(game::BCGame *g, unsigned from, unsigned to) {
    game::BCMove moves[80];
    size_t n = game::legalMoves(g, moves);
    for (size_t i = 0; i < n; i++)
        if (moves[i].from == from && moves[i].to == to) {
            assert(game::apply(g, moves[i], 0));
            return;
        }
    assert(!"missing legal move");
}
// Native validation (no original entrypoint): Run the animation mate test regression assertions.
int main(void) {
    game::BCGame g;
    game::init(&g);
    game::BCMove capture;
    assert(!animationPlan::checkmateMove(&g, &capture));
    move(&g, 0x15, 0x25);
    move(&g, 0x64, 0x44);
    move(&g, 0x16, 0x36);
    move(&g, 0x73, 0x37);
    game::BCMove legal[80];
    assert(game::legalMoves(&g, legal) == 0 && game::inCheck(&g));
    assert(animationPlan::checkmateMove(&g, &capture));
    assert(capture.from == 0x37 && capture.to == 4 && capture.piece == 2 && capture.captured == 1 &&
           !capture.special);
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&g.position, display);
    animationPlan::BCAnimationPlan plan;
    assert(animationPlan::build(&plan, display, capture));
    int attacker = 0, defender = 0;
    for (unsigned i = 0; i < plan.count; i++)
        if (plan.nodes[i].type == 5) {
            attacker += plan.nodes[i].dest == 1;
            defender += plan.nodes[i].dest == 0;
        }
    assert(attacker == 1 && defender == 1);
    /* Original list-order path: use a last-moved piece that does not give check. */
    g.history[g.historyCount - 1] = game::BCMove{0x44, 0x64, 0, 6, 0};
    assert(animationPlan::checkmateMove(&g, &capture) && capture.from == 0x37);
    puts("original BUILDCHE: Fool's Mate king capture and list fallback passed");
}
