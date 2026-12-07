// Recovered from Macintosh Battle Chess (1991).
// Generate legal moves and apply moves to the recovered game state.

#ifndef BC_GAME_H
#define BC_GAME_H

#include "RecoveredCore.h"
#include <stddef.h>
#include <stdint.h>

namespace game {

    /* Original move record: destination, source, special flag, piece, capture. */
    struct BCMove {
        uint16_t to;      /* Destination in engine 0x88 coordinates. */
        uint16_t from;    /* Source in engine 0x88 coordinates. */
        uint16_t special; /* Castling, en passant, or promotion flag. */
        uint8_t piece;    /* Moving piece, or selected promoted piece. */
        uint8_t captured; /* Captured destination piece; zero when no piece is there. */

        constexpr bool isCastle() const {
            return (special & 1) && piece == recoveredCore::kKing;
        }

        constexpr bool isEnPassant() const {
            return (special & 1) && piece == recoveredCore::kPawn;
        }

        constexpr bool isPromotion() const {
            return (special & 1) && piece != recoveredCore::kKing && piece != recoveredCore::kPawn;
        }

        /* Promotion records carry the chosen piece; the source square holds a pawn. */
        constexpr uint8_t movingPiece() const {
            return isPromotion() ? recoveredCore::kPawn : piece;
        }
    };

    constexpr int kMoveCapacity = 80;
    constexpr int kHistoryCapacity = 103;
    constexpr int kSearchHistoryCapacity = kHistoryCapacity + 24;

    constexpr unsigned kExplicitCastling = 1u << 4;

    struct BCGame {
        recoveredCore::Position position;
        /* Original committed slots 1..103 plus hypothetical search slots 104..127.
         * Slot 0 is represented by the lower boundary, not a stored record. */
        BCMove history[kSearchHistoryCapacity];
        /* Number of retained records, including hypothetical moves during search. */
        size_t historyCount;
        /* Zero uses recovered history; FEN rights store Q, K, q, k in bits 0..3. */
        unsigned explicitCastlingRights;
    };

    /* Game lifecycle and committed moves. */

    /* Reset the initial position and clear all retained history. */
    void init(BCGame *game);

    /* Apply an exact legal move record; return 1 on success or 0 on rejection.
     * A non-NULL undoSnapshot distinct from game receives the prior state only on success. */
    int apply(BCGame *game, BCMove move, BCGame *undoSnapshot);

    /* Restore the complete caller-owned game snapshot. */
    void undo(BCGame *game, const BCGame *snapshot);

    /* Move generation. Both output buffers must hold kMoveCapacity records. */

    /* Preserve recovered INITMOVG ordering; the 80-move cap precedes king-safety filtering. */
    size_t pseudoMoves(const BCGame *game, BCMove out[kMoveCapacity]);

    /* Filter pseudo moves for own-king safety while retaining their order. */
    size_t legalMoves(const BCGame *game, BCMove out[kMoveCapacity]);

    /* Board queries. Position board and piece lists must be consistent. */

    /* Test the side-to-move king against the opponent's attacks. */
    int inCheck(const BCGame *game);

    /* CALCCAST 0xc4dc: bit 0 queenside, bit 1 kingside; identity/history only. */
    unsigned castlingRights(const BCGame *game, unsigned side);

    /* Test whether the given side attacks an engine 0x88 square. */
    int attacks(const recoveredCore::Position *position, unsigned side, unsigned square);

    /* Exposed for translation checks; geometry and blockers only, not a move validator. */
    int pieceAttacks(const recoveredCore::Position *position, unsigned piece, unsigned side,
                     unsigned from, unsigned to);

    /* Trusted search operations. Candidates must come from recovered move generation. */

    /* KILLMOVG 0xc8f4: revalidate a previously generated move, not arbitrary input. */
    int killerMoveValid(const BCGame *game, BCMove move);

    /* Trusted SEARCHSM candidate only: apply without regenerating the 80-move list.
     * Position/list state must be consistent. Reject own-king check transactionally.
     * Appends hypothetical history without dropping the retained root records. */
    int searchApply(BCGame *game, BCMove move);

    /* Commit a trusted computer result, retaining only the normal 103-record window. */
    int commitSearchMove(BCGame *game, BCMove move);

} // namespace game

#endif
