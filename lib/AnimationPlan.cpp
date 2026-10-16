#include "AnimationPlan.h"
#include <string.h>
#include <stdbool.h>

namespace animationPlan {
    namespace {
        /* DOWALK 0xd3bc, STARTANI 0x133c4, WAITANIM 0x131f2.
         * Control flow and integer widths retain the recovered C ordering. */
        typedef uint8_t byte;
        typedef uint16_t ushort;
        typedef uint8_t undefined1;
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
        unsigned source = (move.from & 7) | (((move.from >> 1) & 0x38) ^ 0x38);
        unsigned destination = (move.to & 7) | (((move.to >> 1) & 0x38) ^ 0x38);
        if (!board[source] || (move.captured && !board[destination]))
            return 0;
        ushort destinationWork = move.to, sourceWork = move.from;
        uint8_t moving = move.piece, captured = move.captured;
        char defenderPiece;
        byte sourceSquare;
        ushort sourceDisplay, destinationDisplay;
        bool specialPath, walkReachesDestination = true;
        byte destinationSquare, movingPieceAtStep, previousSquare;
        ushort destinationSaved, sourceSaved;
        undefined1 nodeIndex;
        short stepsUntilCombat;
        byte knightDirection = 0, pathSquare, direction = 0;
        undefined1 defenderNode, movementNode = 0;
        sourceDisplay = (sourceWork & 7) | ((((short)sourceWork >> 1) & 0x38U) ^ 0x38);
        destinationDisplay =
            (destinationWork & 7) | ((((short)destinationWork >> 1) & 0x38U) ^ 0x38);
        sourceWork = sourceDisplay;
        sourceSquare = (byte)sourceWork;
        destinationWork = destinationDisplay;
        destinationSquare = (byte)destinationWork;
        if ((byte)sourceWork == (byte)destinationWork) {
            return 0;
        } else {
            if (captured == '\0') {
                stepsUntilCombat = 200;
            } else {
                stepsUntilCombat = 0;
                pathSquare = sourceSquare;
                while (pathSquare != (byte)destinationWork) {
                    if ((pathSquare & 0x38) < ((byte)destinationWork & 0x38)) {
                        pathSquare = pathSquare + 8;
                    } else if (((byte)destinationWork & 0x38) < (pathSquare & 0x38)) {
                        pathSquare = pathSquare - 8;
                    }
                    if ((pathSquare & 7) < ((byte)destinationWork & 7)) {
                        pathSquare = pathSquare + 1;
                    } else if (((byte)destinationWork & 7) < (pathSquare & 7)) {
                        pathSquare = pathSquare - 1;
                    }
                    stepsUntilCombat = stepsUntilCombat + 1;
                }
            }
            specialPath = false;
            destinationSaved = destinationDisplay;
            sourceSaved = sourceDisplay;
            if (moving == 3) {
                specialPath = true;
                destinationWork = destinationDisplay;
                sourceWork = sourceDisplay;
                if (((byte)sourceWork & 0x38) < ((byte)destinationWork & 0x38)) {
                    movementNode = start(plan, 6, sourceDisplay, 1, 0);
                    destinationSaved = destinationWork;
                    sourceSaved = sourceWork;
                } else if ((((byte)sourceWork & 0x38) == ((byte)destinationWork & 0x38)) &&
                           ((board[(byte)sourceWork] & 0x40) == 0)) {
                    movementNode = start(plan, 6, sourceDisplay, 1, 0);
                    destinationSaved = destinationWork;
                    sourceSaved = sourceWork;
                } else {
                    movementNode = start(plan, 6, sourceDisplay, 0, 0);
                    destinationSaved = destinationWork;
                    sourceSaved = sourceWork;
                }
            }
            sourceWork = sourceSaved;
            destinationWork = destinationSaved;
            pathSquare = sourceSquare;
            if (moving == 5) {
                stepsUntilCombat = stepsUntilCombat + -1;
                if ((sourceSquare & 0x38) < (destinationSquare & 0x38)) {
                    if ((sourceSquare + 8 & 0x38) < (destinationSquare & 0x38)) {
                        if ((sourceSquare & 7) < (destinationSquare & 7)) {
                            direction = 2;
                            pathSquare = sourceSquare + 1;
                        } else {
                            direction = 6;
                            pathSquare = sourceSquare - 1;
                        }
                    } else {
                        direction = 4;
                        pathSquare = sourceSquare + 8;
                    }
                } else if ((destinationSquare & 0x38) < (sourceSquare - 8 & 0x38)) {
                    if ((sourceSquare & 7) < (destinationSquare & 7)) {
                        direction = 2;
                        pathSquare = sourceSquare + 1;
                    } else {
                        direction = 6;
                        pathSquare = sourceSquare - 1;
                    }
                } else {
                    direction = 0;
                    pathSquare = sourceSquare - 8;
                }
                nodeIndex = start(plan, 2, sourceDisplay, direction, 0);
                if (board[pathSquare] != '\0') {
                    after(plan, nodeIndex, 8, pathSquare, direction, 0);
                }
                knightDirection = direction;
                movementNode = after(plan, nodeIndex, 1, sourceDisplay, pathSquare, 0);
                specialPath = true;
            }
            if ((pathSquare & 0x38) < (destinationSquare & 0x38)) {
                if ((pathSquare & 7) < (destinationSquare & 7)) {
                    direction = 3;
                } else if ((destinationSquare & 7) < (pathSquare & 7)) {
                    direction = 5;
                } else {
                    direction = 4;
                }
            } else if ((destinationSquare & 0x38) < (pathSquare & 0x38)) {
                if ((pathSquare & 7) < (destinationSquare & 7)) {
                    direction = 1;
                } else if ((destinationSquare & 7) < (pathSquare & 7)) {
                    direction = 7;
                } else {
                    direction = 0;
                }
            } else if ((pathSquare & 7) < (destinationSquare & 7)) {
                direction = 2;
            } else if ((destinationSquare & 7) < (pathSquare & 7)) {
                direction = 6;
            }
            if (moving == 6) {
                if (direction == 2) {
                    direction = 1;
                } else if (direction == 6) {
                    direction = 7;
                }
            }
            if (specialPath) {
                movementNode = after(plan, movementNode, 2, sourceDisplay, direction, 0);
            } else {
                movementNode = start(plan, 2, sourceDisplay, direction, 0);
            }
            if (stepsUntilCombat < 2) {
                defenderPiece = kDisplayToEngine[(byte)board[destinationSquare] & 7];
                if (direction == 1) {
                    if (defenderPiece == '\x04') {
                        movementNode = after(plan, movementNode, 2, destinationDisplay, 5, 0);
                        nodeIndex = after(plan, movementNode, 4, destinationDisplay, 6, 0);
                        defenderNode = after(plan, nodeIndex, 2, destinationDisplay, 3, 0);
                    } else {
                        if (defenderPiece == '\x03') {
                            movementNode = after(plan, movementNode, 6, destinationDisplay, 1, 0);
                        }
                        movementNode = after(plan, movementNode, 2, destinationDisplay, 6, 0);
                        nodeIndex = after(plan, movementNode, 4, destinationDisplay, 6, 0);
                        defenderNode = after(plan, nodeIndex, 2, destinationDisplay, 4, 0);
                    }
                    defenderNode =
                        after(plan, defenderNode, 7, destinationDisplay, destinationDisplay, 0);
                } else {
                    if (defenderPiece == '\x03') {
                        movementNode = after(plan, movementNode, 6, destinationDisplay, 1, 0);
                    } else if (defenderPiece == '\x05') {
                        movementNode = after(plan, movementNode, 2, destinationDisplay, 4, 0);
                    } else {
                        movementNode = after(plan, movementNode, 2, destinationDisplay, 5, 0);
                    }
                    defenderNode =
                        after(plan, movementNode, 7, destinationDisplay, destinationDisplay, 0);
                }
                if ((defenderPiece == '\x03') || (defenderPiece == '\x05')) {
                    defenderNode = after(plan, defenderNode, 2, destinationDisplay, 0, 0);
                } else {
                    defenderNode = after(plan, defenderNode, 2, destinationDisplay, 1, 0);
                }
                nodeIndex = after(plan, defenderNode, 3, destinationDisplay, destinationDisplay, 0);
                after(plan, nodeIndex, 5, destinationDisplay, 0, 0);
                stepsUntilCombat = 200;
            }
            while (previousSquare = pathSquare, movingPieceAtStep = moving,
                   pathSquare != destinationSquare) {
                if ((pathSquare & 0x38) < (destinationSquare & 0x38)) {
                    pathSquare = pathSquare + 8;
                } else if ((destinationSquare & 0x38) < (pathSquare & 0x38)) {
                    pathSquare = pathSquare - 8;
                }
                if ((pathSquare & 7) < (destinationSquare & 7)) {
                    pathSquare = pathSquare + 1;
                } else if ((destinationSquare & 7) < (pathSquare & 7)) {
                    pathSquare = pathSquare - 1;
                }
                if (moving == 5) {
                    if ((board[pathSquare] != '\0') && (pathSquare != destinationSquare)) {
                        after(plan, movementNode, 8, pathSquare, knightDirection, 0);
                    }
                    if (board[previousSquare] != '\0') {
                        after(plan, movementNode, 8, previousSquare, knightDirection + 4 & 7, 0);
                    }
                }
                if ((((board[pathSquare] == '\0') || (pathSquare != destinationSquare)) ||
                     (direction < 4)) ||
                    (6 < direction)) {
                    specialPath = false;
                } else {
                    specialPath = true;
                }
                if (specialPath) {
                    walkReachesDestination = false;
                } else {
                    movementNode = after(plan, movementNode, 1, sourceDisplay, pathSquare, 0);
                }
                stepsUntilCombat = stepsUntilCombat + -1;
                if (stepsUntilCombat < 2) {
                    defenderPiece = kDisplayToEngine[(byte)board[destinationSquare] & 7];
                    if (direction == 1) {
                        if (defenderPiece == '\x04') {
                            movementNode = after(plan, movementNode, 2, destinationDisplay, 5, 0);
                            nodeIndex = after(plan, movementNode, 4, destinationDisplay, 6, 0);
                            defenderNode = after(plan, nodeIndex, 2, destinationDisplay, 3, 0);
                        } else {
                            if (defenderPiece == '\x03') {
                                movementNode =
                                    after(plan, movementNode, 6, destinationDisplay, 1, 0);
                            }
                            movementNode = after(plan, movementNode, 2, destinationDisplay, 6, 0);
                            nodeIndex = after(plan, movementNode, 4, destinationDisplay, 6, 0);
                            defenderNode = after(plan, nodeIndex, 2, destinationDisplay, 4, 0);
                        }
                        defenderNode =
                            after(plan, defenderNode, 7, destinationDisplay, destinationDisplay, 0);
                    } else {
                        if (defenderPiece == '\x03') {
                            movementNode = after(plan, movementNode, 6, destinationDisplay, 1, 0);
                        } else if (defenderPiece == '\x05') {
                            movementNode = after(plan, movementNode, 2, destinationDisplay, 4, 0);
                        } else {
                            movementNode = after(plan, movementNode, 2, destinationDisplay, 5, 0);
                        }
                        defenderNode =
                            after(plan, movementNode, 7, destinationDisplay, destinationDisplay, 0);
                    }
                    if ((defenderPiece == '\x03') || (defenderPiece == '\x05')) {
                        defenderNode = after(plan, defenderNode, 2, destinationDisplay, 0, 0);
                    } else {
                        defenderNode = after(plan, defenderNode, 2, destinationDisplay, 1, 0);
                    }
                    nodeIndex =
                        after(plan, defenderNode, 3, destinationDisplay, destinationDisplay, 0);
                    after(plan, nodeIndex, 5, destinationDisplay, 0, 0);
                    stepsUntilCombat = 200;
                }
            }
            if (captured != '\0') {
                if (walkReachesDestination) {
                    if ((moving == 3) || (moving == 5)) {
                        movementNode = after(plan, movementNode, 2, sourceDisplay, 0, 0);
                    } else {
                        movementNode = after(plan, movementNode, 2, sourceDisplay, 1, 0);
                    }
                }
                nodeIndex = after(plan, movementNode, 7, sourceDisplay, destinationDisplay, 1);
                if ((movingPieceAtStep == 3) || (movingPieceAtStep == 5)) {
                    movementNode = after(plan, nodeIndex, 2, sourceDisplay, 4, 0);
                    direction = 4;
                } else {
                    movementNode = after(plan, nodeIndex, 2, sourceDisplay, 5, 0);
                }
                nodeIndex = after(plan, movementNode, 3, sourceDisplay, sourceDisplay, 0);
                nodeIndex = after(plan, nodeIndex, 5, sourceDisplay, 1, 0);
                movementNode = after(plan, nodeIndex, 7, sourceDisplay, destinationDisplay, 2);
            }
            if (moving == 3) {
                if ((direction == 2) || (direction == 6)) {
                    if ((board[sourceSquare] & 0x40) == 0) {
                        nodeIndex = after(plan, movementNode, 2, sourceDisplay, 4, 0);
                        movementNode = after(plan, nodeIndex, 6, sourceDisplay, 3, 0);
                    } else {
                        nodeIndex = after(plan, movementNode, 2, sourceDisplay, 0, 0);
                        movementNode = after(plan, nodeIndex, 6, sourceDisplay, 2, 0);
                    }
                } else if (direction == 0) {
                    movementNode = after(plan, movementNode, 6, sourceDisplay, 2, 0);
                } else {
                    movementNode = after(plan, movementNode, 6, sourceDisplay, 3, 0);
                }
            } else if (moving == 4) {
                if ((direction == 0) || (3 < direction)) {
                    if ((board[sourceSquare] & 0x40) == 0) {
                        movementNode = after(plan, movementNode, 2, sourceDisplay, 5, 0);
                    } else {
                        movementNode = after(plan, movementNode, 2, sourceDisplay, 7, 0);
                    }
                } else if ((board[sourceSquare] & 0x40) == 0) {
                    movementNode = after(plan, movementNode, 2, sourceDisplay, 3, 0);
                } else {
                    movementNode = after(plan, movementNode, 2, sourceDisplay, 1, 0);
                }
            } else if ((board[sourceSquare] & 0x40) == 0) {
                movementNode = after(plan, movementNode, 2, sourceDisplay, 4, 0);
            } else {
                movementNode = after(plan, movementNode, 2, sourceDisplay, 0, 0);
            }
            after(plan, movementNode, 3, sourceDisplay, destinationDisplay, 0);
        }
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
        const Position *position = &game->position;
        unsigned target = position->pieces[position->side][0].square, side = position->opponent;
        game::BCMove last = game->history[game->historyCount - 1];
        if (!last.piece)
            return 0;
        if (game::pieceAttacks(position, last.piece, side, last.to, target)) {
            *out = game::BCMove{(uint16_t)target, last.to, 0, last.piece, 1};
            return 1;
        }
        for (int i = 1; i <= position->last_piece[side] && i < 16; i++) {
            PieceEntry entry = position->pieces[side][i];
            if (entry.piece &&
                game::pieceAttacks(position, entry.piece, side, entry.square, target)) {
                *out = game::BCMove{(uint16_t)target, entry.square, 0, entry.piece, 1};
                return 1;
            }
        }
        return 0;
    }

} // namespace animationPlan
