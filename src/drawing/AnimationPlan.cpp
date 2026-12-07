// Based on recovered Macintosh Battle Chess animation routines.
// Build playback graphs for moves, captures, promotions, and checkmate.

#include "AnimationPlan.h"
#include "Animation.h"
#include <string.h>

namespace animationPlan {
    namespace {
        /* DOWALK 0xd3bc, STARTANI 0x133c4, WAITANIM 0x131f2.
         * Control flow and integer widths retain the recovered C ordering. */
        const uint8_t kDisplayToEngine[8] = {0, 4, 1, 5, 6, 2, 3, 0};

        /* Native helper (no direct original address).
         * Purpose: Allocate one bounded native script node using the original eight-byte record
         * layout. */
        uint8_t add(BCAnimationPlan *plan, uint8_t type, uint8_t source, uint8_t dest,
                    uint8_t arg) {
            if (plan->count >= 32) {
                plan->count = 33;
                return 0;
            }
            uint8_t i = plan->count++;
            plan->nodes[i] = BCAnimationNode{type, 2, 255, 255, source, dest, arg, 0};
            plan->last = i;
            return i;
        }

        /* Original: STARTANI, file offset 0x133c4.
         * Purpose: Create the root animation node. */
        uint8_t start(BCAnimationPlan *plan, uint8_t type, uint8_t source, uint8_t dest,
                      uint8_t arg) {
            plan->root = add(plan, type, source, dest, arg);
            return plan->root;
        }

        /* Original: WAITANIM, file offset 0x131f2.
         * Purpose: Attach successor work or append it to that successor parallel chain. */
        uint8_t after(BCAnimationPlan *plan, uint8_t parent, uint8_t type, uint8_t source,
                      uint8_t dest, uint8_t arg) {
            uint8_t i = add(plan, type, source, dest, arg);
            if (plan->count > 32)
                return i;
            if (plan->nodes[parent].next == 255)
                plan->nodes[parent].next = i;
            else {
                parent = plan->nodes[parent].next;
                while (plan->nodes[parent].parallel != 255)
                    parent = plan->nodes[parent].parallel;
                plan->nodes[parent].parallel = i;
            }
            return i;
        }

        using animation::kApproach;
        using animation::kCombat;
        using animation::kHalfWalk;
        using animation::kSlide;
        using animation::kStand;
        using animation::kTransform;
        using animation::kTurn;
        using animation::kWalk;

        // Native decomposition of DOWALK (0xd3bc); these are not separate original routines.
        uint8_t displaySquare(uint16_t engineSquare) {
            return (engineSquare & 7) | (((engineSquare >> 1) & 0x38) ^ 0x38);
        }

        uint8_t stepToward(uint8_t square, uint8_t destination) {
            if ((square & 0x38) < (destination & 0x38)) {
                square += 8;
            } else if ((destination & 0x38) < (square & 0x38)) {
                square -= 8;
            }
            if ((square & 7) < (destination & 7)) {
                ++square;
            } else if ((destination & 7) < (square & 7)) {
                --square;
            }
            return square;
        }

        int16_t stepsBetween(uint8_t square, uint8_t destination) {
            int16_t steps = 0;
            while (square != destination) {
                square = stepToward(square, destination);
                ++steps;
            }
            return steps;
        }

        uint8_t directionToward(uint8_t square, uint8_t destination, uint8_t fallbackDirection) {
            if ((square & 0x38) < (destination & 0x38)) {
                if ((square & 7) < (destination & 7)) {
                    return 3;
                } else if ((destination & 7) < (square & 7)) {
                    return 5;
                }
                return 4;
            }
            if ((destination & 0x38) < (square & 0x38)) {
                if ((square & 7) < (destination & 7)) {
                    return 1;
                } else if ((destination & 7) < (square & 7)) {
                    return 7;
                }
                return 0;
            }
            if ((square & 7) < (destination & 7)) {
                return 2;
            } else if ((destination & 7) < (square & 7)) {
                return 6;
            }
            return fallbackDirection;
        }

        struct KnightStep {
            uint8_t square, direction;
        };

        KnightStep knightFirstStep(uint8_t source, uint8_t destination) {
            if ((source & 0x38) < (destination & 0x38)) {
                if (((source + 8) & 0x38) >= (destination & 0x38)) {
                    return {static_cast<uint8_t>(source + 8), 4};
                }
            } else if ((destination & 0x38) >= ((source - 8) & 0x38)) {
                return {static_cast<uint8_t>(source - 8), 0};
            }
            if ((source & 7) < (destination & 7)) {
                return {static_cast<uint8_t>(source + 1), 2};
            }
            return {static_cast<uint8_t>(source - 1), 6};
        }

        uint8_t prepareDefender(BCAnimationPlan *plan, uint8_t movementNode, uint8_t destination,
                                uint8_t direction, uint8_t defenderPiece) {
            uint8_t defenderNode;
            if (direction == 1) {
                if (defenderPiece == 4) {
                    movementNode = after(plan, movementNode, kTurn, destination, 5, 0);
                    uint8_t halfWalk = after(plan, movementNode, kHalfWalk, destination, 6, 0);
                    defenderNode = after(plan, halfWalk, kTurn, destination, 3, 0);
                } else {
                    if (defenderPiece == 3) {
                        movementNode = after(plan, movementNode, kTransform, destination, 1, 0);
                    }
                    movementNode = after(plan, movementNode, kTurn, destination, 6, 0);
                    uint8_t halfWalk = after(plan, movementNode, kHalfWalk, destination, 6, 0);
                    defenderNode = after(plan, halfWalk, kTurn, destination, 4, 0);
                }
                defenderNode = after(plan, defenderNode, kApproach, destination, destination, 0);
            } else {
                if (defenderPiece == 3) {
                    movementNode = after(plan, movementNode, kTransform, destination, 1, 0);
                } else if (defenderPiece == 5) {
                    movementNode = after(plan, movementNode, kTurn, destination, 4, 0);
                } else {
                    movementNode = after(plan, movementNode, kTurn, destination, 5, 0);
                }
                defenderNode = after(plan, movementNode, kApproach, destination, destination, 0);
            }
            uint8_t facing = (defenderPiece == 3 || defenderPiece == 5) ? 0 : 1;
            defenderNode = after(plan, defenderNode, kTurn, destination, facing, 0);
            defenderNode = after(plan, defenderNode, kStand, destination, destination, 0);
            after(plan, defenderNode, kCombat, destination, 0, 0);
            // The attacker continues beside the defender branch, not after its combat node.
            return movementNode;
        }

        uint8_t appendAttackerCapture(BCAnimationPlan *plan, uint8_t movementNode, uint8_t source,
                                      uint8_t destination, uint8_t movingPiece,
                                      bool walkReachesDestination) {
            bool rookOrKnight = movingPiece == 3 || movingPiece == 5;
            if (walkReachesDestination) {
                movementNode = after(plan, movementNode, kTurn, source, rookOrKnight ? 0 : 1, 0);
            }
            movementNode = after(plan, movementNode, kApproach, source, destination, 1);
            movementNode = after(plan, movementNode, kTurn, source, rookOrKnight ? 4 : 5, 0);
            movementNode = after(plan, movementNode, kStand, source, source, 0);
            movementNode = after(plan, movementNode, kCombat, source, 1, 0);
            return after(plan, movementNode, kApproach, source, destination, 2);
        }

        uint8_t restoreFacing(BCAnimationPlan *plan, uint8_t movementNode, uint8_t source,
                              uint8_t movingPiece, uint8_t direction, bool sideFlag) {
            if (movingPiece == 3) {
                if (direction == 2 || direction == 6) {
                    movementNode = after(plan, movementNode, kTurn, source, sideFlag ? 0 : 4, 0);
                    movementNode =
                        after(plan, movementNode, kTransform, source, sideFlag ? 2 : 3, 0);
                } else {
                    movementNode =
                        after(plan, movementNode, kTransform, source, direction == 0 ? 2 : 3, 0);
                }
            } else if (movingPiece == 4) {
                uint8_t facing =
                    (direction == 0 || direction > 3) ? (sideFlag ? 7 : 5) : (sideFlag ? 1 : 3);
                movementNode = after(plan, movementNode, kTurn, source, facing, 0);
            } else {
                movementNode = after(plan, movementNode, kTurn, source, sideFlag ? 0 : 4, 0);
            }
            return movementNode;
        }
    } // namespace

    /* Original: DOWALK, file offset 0xd3bc.
     * Purpose: Build the ordinary-move choreography graph with original branch and node order. */
    int build(BCAnimationPlan *plan, const uint8_t board[64], game::BCMove move) {
        if (!plan || !board || move.special || (move.to & 0x88) || (move.from & 0x88) ||
            move.to > 0x77 || move.from > 0x77 || move.piece < 1 || move.piece > 6 ||
            move.captured > 6)
            return 0;
        memset(plan, 0, sizeof(*plan));
        memcpy(plan->display, board, 64);
        uint8_t source = displaySquare(move.from), destination = displaySquare(move.to);
        if (!board[source] || (move.captured && !board[destination]) || source == destination)
            return 0;

        int16_t stepsUntilCombat = move.captured ? stepsBetween(source, destination) : 200;
        uint8_t pathSquare = source, direction = 0, knightDirection = 0, movementNode = 0;
        bool hasPrelude = false, walkReachesDestination = true;
        if (move.piece == 3) {
            bool transform = (source & 0x38) < (destination & 0x38) ||
                             ((source & 0x38) == (destination & 0x38) && !(board[source] & 0x40));
            movementNode = start(plan, kTransform, source, transform ? 1 : 0, 0);
            hasPrelude = true;
        }
        if (move.piece == 5) {
            --stepsUntilCombat;
            KnightStep step = knightFirstStep(source, destination);
            pathSquare = step.square;
            direction = knightDirection = step.direction;
            movementNode = start(plan, kTurn, source, direction, 0);
            if (board[pathSquare]) {
                after(plan, movementNode, kSlide, pathSquare, direction, 0);
            }
            movementNode = after(plan, movementNode, kWalk, source, pathSquare, 0);
            hasPrelude = true;
        }
        direction = directionToward(pathSquare, destination, direction);
        if (move.piece == 6) {
            if (direction == 2) {
                direction = 1;
            } else if (direction == 6) {
                direction = 7;
            }
        }
        movementNode = hasPrelude ? after(plan, movementNode, kTurn, source, direction, 0)
                                  : start(plan, kTurn, source, direction, 0);
        if (stepsUntilCombat < 2) {
            movementNode = prepareDefender(plan, movementNode, destination, direction,
                                           kDisplayToEngine[board[destination] & 7]);
            stepsUntilCombat = 200;
        }
        while (pathSquare != destination) {
            uint8_t previousSquare = pathSquare;
            pathSquare = stepToward(pathSquare, destination);
            if (move.piece == 5) {
                if (board[pathSquare] && pathSquare != destination) {
                    after(plan, movementNode, kSlide, pathSquare, knightDirection, 0);
                }
                if (board[previousSquare]) {
                    after(plan, movementNode, kSlide, previousSquare, (knightDirection + 4) & 7, 0);
                }
            }
            bool skipFinalWalk =
                board[pathSquare] && pathSquare == destination && direction >= 4 && direction <= 6;
            if (skipFinalWalk) {
                walkReachesDestination = false;
            } else {
                movementNode = after(plan, movementNode, kWalk, source, pathSquare, 0);
            }
            --stepsUntilCombat;
            if (stepsUntilCombat < 2) {
                movementNode = prepareDefender(plan, movementNode, destination, direction,
                                               kDisplayToEngine[board[destination] & 7]);
                stepsUntilCombat = 200;
            }
        }
        if (move.captured) {
            movementNode = appendAttackerCapture(plan, movementNode, source, destination,
                                                 move.piece, walkReachesDestination);
            if (move.piece == 3 || move.piece == 5) {
                direction = 4;
            }
        }
        movementNode =
            restoreFacing(plan, movementNode, source, move.piece, direction, board[source] & 0x40);
        after(plan, movementNode, kStand, source, destination, 0);
        return plan->count <= 32;
    }

    /* Original: DOWALK, file offset 0xd3bc.
     * Purpose: Translate its special-move prelude into sequential ordinary moves. */
    size_t splitMove(game::BCMove move, game::BCMove out[2]) {
        if (!out)
            return 0;
        if (!move.special) {
            out[0] = move;
            return 1;
        }
        if (move.piece != 1 && move.piece != 6) {
            move.special = 0;
            move.piece = 6;
            out[0] = move;
            return 1;
        }
        if (move.piece == 6) {
            unsigned intermediate = (move.from & 0x70) | (move.to & 7);
            out[0] = game::BCMove{(uint16_t)intermediate, move.from, 0, 6, 6};
            out[1] = game::BCMove{move.to, (uint16_t)intermediate, 0, 6, 0};
        } else {
            out[0] = move;
            out[0].special = 0;
            out[0].captured = 0;
            out[1] = game::BCMove{(uint16_t)((move.to & 0xf0) | ((move.to & 7) == 6 ? 5 : 3)),
                                  (uint16_t)((move.from & 0xf0) | ((move.to & 7) == 6 ? 7 : 0)), 0,
                                  3, 0};
        }
        return 2;
    }

    /* BUILDCHE 0x739e and DOCHECKM 0x716a. The original null record at
     * 0xf99d8 is {8,8,0,0,0}; moving piece zero suppresses DOWALK. */
    /* Original: BUILDCHE, file offset 0x739e.
     * Purpose: Choose the presentation-only king capture used by DOCHECKM (0x716a). */
    int checkmateMove(const game::BCGame *game, game::BCMove *out) {
        if (!game || !out || game->position.side > 1 || game->position.opponent > 1)
            return 0;
        *out = game::BCMove{8, 8, 0, 0, 0};
        if (!game->historyCount || !game::inCheck(game))
            return 0;
        const recoveredCore::Position *position = &game->position;
        unsigned target = position->pieces[position->side][0].square, side = position->opponent;
        game::BCMove last = game->history[game->historyCount - 1];
        if (!last.piece)
            return 0;
        if (game::pieceAttacks(position, last.piece, side, last.to, target)) {
            *out = game::BCMove{(uint16_t)target, last.to, 0, last.piece, 1};
            return 1;
        }
        for (int i = 1; i <= position->lastPiece[side] && i < 16; i++) {
            recoveredCore::PieceEntry entry = position->pieces[side][i];
            if (entry.piece &&
                game::pieceAttacks(position, entry.piece, side, entry.square, target)) {
                *out = game::BCMove{(uint16_t)target, entry.square, 0, entry.piece, 1};
                return 1;
            }
        }
        return 0;
    }

} // namespace animationPlan
