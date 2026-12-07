// Based on recovered Macintosh Battle Chess animation routines.
// Build the ordinary-move path, from the movement prelude to the final stand.

#include "MoveAnimationPlan.h"
#include "../AnimationTypes.h"

namespace animationPlan::detail {
    namespace {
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
            uint8_t square;
            uint8_t direction;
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
    } // namespace

    MoveAnimationPlan::MoveAnimationPlan(BCAnimationPlan &plan, const uint8_t *board,
                                         game::BCMove move, uint8_t source, uint8_t destination)
        : graph(plan), board(board), move(move), source(source), destination(destination),
          pathSquare(source),
          stepsUntilCombat(move.captured ? stepsBetween(source, destination) : 200) {
    }

    void MoveAnimationPlan::build() {
        beginMovement();
        prepareDefenderWhenClose();
        appendPath();
        if (move.captured) {
            appendAttackerCapture();
            if (move.piece == 3 || move.piece == 5) {
                direction = 4;
            }
        }
        restoreFacing(board[source] & 0x40);
        graph.after(movementNode, animation::kStand, source, destination, 0);
    }

    void MoveAnimationPlan::beginMovement() {
        using animation::kSlide;
        using animation::kTransform;
        using animation::kTurn;
        using animation::kWalk;

        bool hasPrelude = false;
        if (move.piece == 3) {
            bool transform = (source & 0x38) < (destination & 0x38) ||
                             ((source & 0x38) == (destination & 0x38) && !(board[source] & 0x40));
            movementNode = graph.start(kTransform, source, transform ? 1 : 0, 0);
            hasPrelude = true;
        }
        if (move.piece == 5) {
            --stepsUntilCombat;
            KnightStep step = knightFirstStep(source, destination);
            pathSquare = step.square;
            direction = knightDirection = step.direction;
            movementNode = graph.start(kTurn, source, direction, 0);
            if (board[pathSquare]) {
                graph.after(movementNode, kSlide, pathSquare, direction, 0);
            }
            movementNode = graph.after(movementNode, kWalk, source, pathSquare, 0);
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
        movementNode = hasPrelude ? graph.after(movementNode, kTurn, source, direction, 0)
                                  : graph.start(kTurn, source, direction, 0);
    }

    void MoveAnimationPlan::appendPath() {
        using animation::kSlide;
        using animation::kWalk;

        while (pathSquare != destination) {
            uint8_t previousSquare = pathSquare;
            pathSquare = stepToward(pathSquare, destination);
            if (move.piece == 5) {
                if (board[pathSquare] && pathSquare != destination) {
                    graph.after(movementNode, kSlide, pathSquare, knightDirection, 0);
                }
                if (board[previousSquare]) {
                    graph.after(movementNode, kSlide, previousSquare, (knightDirection + 4) & 7, 0);
                }
            }
            bool skipFinalWalk =
                board[pathSquare] && pathSquare == destination && direction >= 4 && direction <= 6;
            if (skipFinalWalk) {
                walkReachesDestination = false;
            } else {
                movementNode = graph.after(movementNode, kWalk, source, pathSquare, 0);
            }
            --stepsUntilCombat;
            prepareDefenderWhenClose();
        }
    }

    void MoveAnimationPlan::restoreFacing(bool sideFlag) {
        using animation::kTransform;
        using animation::kTurn;

        if (move.piece == 3) {
            if (direction == 2 || direction == 6) {
                movementNode = graph.after(movementNode, kTurn, source, sideFlag ? 0 : 4, 0);
                movementNode = graph.after(movementNode, kTransform, source, sideFlag ? 2 : 3, 0);
            } else {
                movementNode =
                    graph.after(movementNode, kTransform, source, direction == 0 ? 2 : 3, 0);
            }
        } else if (move.piece == 4) {
            uint8_t facing =
                (direction == 0 || direction > 3) ? (sideFlag ? 7 : 5) : (sideFlag ? 1 : 3);
            movementNode = graph.after(movementNode, kTurn, source, facing, 0);
        } else {
            movementNode = graph.after(movementNode, kTurn, source, sideFlag ? 0 : 4, 0);
        }
    }
} // namespace animationPlan::detail
