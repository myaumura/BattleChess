// Recovered from Macintosh Battle Chess (1991).
// Validate custom board positions and commit them to the game.

#include "SetupBoard.h"
#include <stdlib.h>
#include <string.h>

namespace setupBoard {
    /* Original: CHECKBOA, file offset 0x6eb8.
     * Purpose: Validate setup positions in original error priority, with native bounds checks. */
    const char *validate(const recoveredCore::Position *position) {
        unsigned pieceCount[2] = {}, kingCount[2] = {}, kingSquare[2] = {};
        if (!position || position->side > 1)
            return "Invalid board data.";
        for (unsigned square = 0; square < 120; ++square) {
            if (square & 0x88)
                continue;
            recoveredCore::Square cell = position->board[square];
            if (cell.piece > 6 || cell.side > 1)
                return "Invalid board data.";
            if (!cell.piece)
                continue;
            ++pieceCount[cell.side];
            if (cell.piece == 1) {
                ++kingCount[cell.side];
                kingSquare[cell.side] = square;
            }
        }
        if (pieceCount[0] > 16)
            return "White has too many pieces.";
        if (pieceCount[1] > 16)
            return "Black has too many pieces.";
        if (kingCount[0] > 1)
            return "White has too many Kings.";
        if (kingCount[1] > 1)
            return "Black has too many Kings.";
        if (!kingCount[0])
            return "White needs a King.";
        if (!kingCount[1])
            return "Black needs a King.";
        if (abs((int)(kingSquare[0] / 16) - (int)(kingSquare[1] / 16)) <= 1 &&
            abs((int)(kingSquare[0] % 16) - (int)(kingSquare[1] % 16)) <= 1)
            return "Kings are adjacent.";
        for (unsigned file = 0; file < 8; ++file)
            if (position->board[file].piece == 6 || position->board[file + 0x70].piece == 6)
                return "Pawns in final rank.";
        recoveredCore::Position rebuilt = *position;
        recoveredCore::calculatePieceLists(&rebuilt);
        if (game::attacks(&rebuilt, position->side, kingSquare[position->side ^ 1]))
            return position->side ? "White is in Check." : "Black is in Check.";
        return nullptr;
    }

    /* Original: FUN_000070ce, file offset 0x70ce.
     * Purpose: Commit a valid setup, rebuild piece lists, and clear native move history. */
    int commit(game::BCGame *game, const recoveredCore::Position *position) {
        if (!game || validate(position))
            return 0;
        recoveredCore::Position rebuilt = *position;
        rebuilt.opponent = rebuilt.side ^ 1;
        recoveredCore::calculatePieceLists(&rebuilt);
        memset(game, 0, sizeof *game);
        game->position = rebuilt;
        return 1;
    }

} // namespace setupBoard
