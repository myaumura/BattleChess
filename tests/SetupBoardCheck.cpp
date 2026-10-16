#include "SetupBoard.h"
#include <assert.h>
#include <string.h>
// Native validation (no original entrypoint): Run the setup board check regression assertions.
int main(void) {
    recoveredCore::Position p = {};
    recoveredCore::resetBoard(&p);
    assert(!setupBoard::validate(&p));
    game::BCGame g = {};
    g.historyCount = 4;
    assert(setupBoard::commit(&g, &p) && g.historyCount == 0);
    p.board[4].piece = 0;
    assert(strcmp(setupBoard::validate(&p), "White needs a King.") == 0);
    memset(&p, 0, sizeof p);
    recoveredCore::insertPiece(&p, 1, 0, 0);
    recoveredCore::insertPiece(&p, 1, 1, 0x11);
    assert(strcmp(setupBoard::validate(&p), "Kings are adjacent.") == 0);
    p.board[0x11].piece = 0;
    recoveredCore::insertPiece(&p, 1, 1, 0x77);
    recoveredCore::insertPiece(&p, 6, 0, 3);
    assert(strcmp(setupBoard::validate(&p), "Pawns in final rank.") == 0);
    p.board[3].piece = 0;
    recoveredCore::insertPiece(&p, 3, 0, 7);
    assert(strcmp(setupBoard::validate(&p), "Black is in Check.") == 0);
    p.side = 1;
    assert(!setupBoard::validate(&p)); /* side to move may itself be checked */
    recoveredCore::insertPiece(&p, 2, 0, 0x30);
    for (unsigned i = 0x10; i < 0x30; ++i)
        if (!(i & 0x88))
            recoveredCore::insertPiece(&p, 6, 0, i);
    assert(strcmp(setupBoard::validate(&p), "White has too many pieces.") == 0);
    return 0;
}
