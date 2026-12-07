// Recovered from Macintosh Battle Chess (1991).
// Handle board indexing, piece lists, packed positions, and input messages.

/*
 * Native interface to the hand-translated Macintosh routines.
 * Original offsets and deliberate changes are documented in RecoveredCore.cpp.
 */

#ifndef BC_RECOVERED_CORE_H
#define BC_RECOVERED_CORE_H

#include <stdint.h>
#include <stddef.h>

namespace recoveredCore {

    constexpr uint8_t kKing = 1;
    constexpr uint8_t kPawn = 6;

    struct Square {
        uint8_t piece;
        uint8_t side;
        int16_t listIndex;
    };

    struct PieceEntry {
        uint8_t square;
        uint8_t piece;
    };

    struct Position {
        Square board[120];        /* A5-0x6c54, 4 bytes per 0x88 square */
        PieceEntry pieces[2][16]; /* A5-0x6a74 */
        int16_t lastNonpawn[2];   /* A5-0x6a34: last index, NOT count */
        int16_t lastPiece[2];     /* A5-0x6a30: last index, NOT count */
        uint8_t side, opponent;   /* A5-0x6a2c and A5-0x6a2b */
    };

    constexpr bool isBoardSquare(int square) {
        return square >= 0 && square < 120 && !(square & 0x88);
    }

    int calcSquare(unsigned char file, unsigned char rank);
    void clearPieceLists(Position *p);
    void calculatePieceLists(Position *p);
    void fillSave(const Position *p, uint8_t out[33]);
    void expandSaveBoard(Position *p, const uint8_t in[33]);
    void setupDisplayBoard(const Position *p, uint8_t display[64]);
    void availableToMove(const uint8_t display[64], int side, uint8_t rows[8]);
    size_t successorMessage(size_t offset);
    void mouseMoveMessage(uint8_t ring[160], size_t *offset, uint16_t x, uint16_t y);
    /* Additional translations; see Board.cpp for assembly provenance. */
    int insertPiece(Position *p, unsigned piece, unsigned side, unsigned square);
    void resetBoard(Position *p);

} // namespace recoveredCore

#endif
