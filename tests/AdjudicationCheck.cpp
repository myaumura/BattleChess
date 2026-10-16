#include "../lib/Adjudication.h"
#include <cassert>
#include <cstdio>
#include <cstring>
// Native validation (no original entrypoint): Apply a selected legal move while checking that it
// exists.
static void applyMove(game::BCGame &game, unsigned from, unsigned to) {
    game::BCMove moves[game::kMoveCapacity];
    size_t n = game::legalMoves(&game, moves);
    for (size_t i = 0; i < n; ++i)
        if (moves[i].from == from && moves[i].to == to) {
            assert(game::apply(&game, moves[i], nullptr));
            return;
        }
    assert(!"missing legal move");
}

static void checkLongPieceCycle() {
    const unsigned cycle[][2] = {
        {6, 0x25},    {0x76, 0x55}, {0x25, 0x46}, {0x55, 0x36},
        {0x46, 0x27}, {0x36, 0x57}, {0x27, 6},    {0x57, 0x76},
    };
    game::BCGame game;
    game::init(&game);
    for (int round = 0; round < 2; ++round) {
        for (size_t i = 0; i < sizeof cycle / sizeof cycle[0]; ++i) {
            applyMove(game, cycle[i][0], cycle[i][1]);
            if (round == 0 && i < 7) {
                assert(adjudication::repetitions(game, false) == 1);
            }
        }
        assert(adjudication::repetitions(game, false) == round + 2);
        assert(adjudication::repetitions(game, true) == 1);
    }
    assert(adjudication::fiftyMoves(game) == 16);
    game.history[15].captured = 6;
    assert(adjudication::fiftyMoves(game) == 0 && adjudication::repetitions(game, false) == 1);
}

// Native validation (no original entrypoint): Run the adjudication check regression assertions.
int main() {
    checkLongPieceCycle();
    game::BCGame g, snapshot;
    game::init(&g);
    assert(adjudication::adjudicate(g) == adjudication::Outcome::ongoing &&
           adjudication::repetitions(g, false) == 1);
    for (int i = 0; i < 2; ++i) {
        applyMove(g, 6, 0x25);
        applyMove(g, 0x76, 0x55);
        applyMove(g, 0x25, 6);
        applyMove(g, 0x55, 0x76);
        assert(adjudication::repetitions(g, false) == i + 2);
        assert(adjudication::repetitions(g, true) == 2);
    }
    assert(adjudication::fiftyMoves(g) == 8);
    assert(adjudication::computerResignation(g, 8, 0) == 0x282);
    snapshot = g;
    applyMove(g, 0x14, 0x34);
    assert(adjudication::fiftyMoves(g) == 0 && adjudication::repetitions(g, false) == 1);
    game::undo(&g, &snapshot);
    assert(adjudication::repetitions(g, false) == 3);
    /* Original special flag is a barrier even for a non-pawn, non-capture. */
    g.history[7].special = 1;
    assert(adjudication::fiftyMoves(g) == 0 && adjudication::repetitions(g, false) == 1);
    game::init(&g);
    for (int i = 0; i < 100; ++i)
        g.history[i] =
            game::BCMove{static_cast<uint16_t>(i + 1), static_cast<uint16_t>(i), 0, 5, 0};
    g.historyCount = 100;
    assert(adjudication::fiftyMoves(g) == 100 &&
           adjudication::computerResignation(g, 100, 0) == 0x282);
    game::init(&g);
    assert(!adjudication::computerResignation(g, 119, -2175));
    assert(adjudication::computerResignation(g, 120, 0) == 0x282);
    assert(adjudication::computerResignation(g, 0, -2176) == 0x282);
    g.position.side = 1;
    assert(adjudication::computerResignation(g, 120, 0) == 0x2a0);
    game::init(&g);
    applyMove(g, 0x15, 0x25);
    applyMove(g, 0x64, 0x44);
    applyMove(g, 0x16, 0x36);
    applyMove(g, 0x73, 0x37);
    assert(adjudication::adjudicate(g) == adjudication::Outcome::checkmate);
    g = {};
    g.position.side = 1;
    g.position.opponent = 0;
    recoveredCore::insertPiece(&g.position, 1, 1, 0x70);
    recoveredCore::insertPiece(&g.position, 1, 0, 0x52);
    recoveredCore::insertPiece(&g.position, 2, 0, 0x51);
    recoveredCore::calculatePieceLists(&g.position);
    assert(adjudication::adjudicate(g) == adjudication::Outcome::stalemate);
    assert(!std::strcmp(adjudication::endingMessage(0x458), "Check and mate."));
    assert(!std::strcmp(adjudication::endingMessage(0x468), "Stalemate. How boring!"));
    std::puts("Original repetition chains, reversible-move barriers, resignation gates and endings "
              "passed");
}
