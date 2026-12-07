// Based on recovered Macintosh Battle Chess animation routines.
// Append the original defender and attacker branches for a capture.

#include "MoveAnimationPlan.h"
#include "../AnimationTypes.h"

namespace animationPlan::detail {
    namespace {
        /* DOWALK 0xd3bc, STARTANI 0x133c4, WAITANIM 0x131f2.
         * Control flow and integer widths retain the recovered C ordering. */
        const uint8_t kDisplayToEngine[8] = {0, 4, 1, 5, 6, 2, 3, 0};

        using animation::kApproach;
        using animation::kCombat;
        using animation::kHalfWalk;
        using animation::kStand;
        using animation::kTransform;
        using animation::kTurn;
    } // namespace

    void MoveAnimationPlan::prepareDefenderWhenClose() {
        if (stepsUntilCombat < 2) {
            prepareDefender(kDisplayToEngine[board[destination] & 7]);
            stepsUntilCombat = 200;
        }
    }

    void MoveAnimationPlan::prepareDefender(uint8_t defenderPiece) {
        uint8_t defenderNode;
        if (direction == 1) {
            if (defenderPiece == 4) {
                movementNode = graph.after(movementNode, kTurn, destination, 5, 0);
                uint8_t halfWalk = graph.after(movementNode, kHalfWalk, destination, 6, 0);
                defenderNode = graph.after(halfWalk, kTurn, destination, 3, 0);
            } else {
                if (defenderPiece == 3) {
                    movementNode = graph.after(movementNode, kTransform, destination, 1, 0);
                }
                movementNode = graph.after(movementNode, kTurn, destination, 6, 0);
                uint8_t halfWalk = graph.after(movementNode, kHalfWalk, destination, 6, 0);
                defenderNode = graph.after(halfWalk, kTurn, destination, 4, 0);
            }
            defenderNode = graph.after(defenderNode, kApproach, destination, destination, 0);
        } else {
            if (defenderPiece == 3) {
                movementNode = graph.after(movementNode, kTransform, destination, 1, 0);
            } else if (defenderPiece == 5) {
                movementNode = graph.after(movementNode, kTurn, destination, 4, 0);
            } else {
                movementNode = graph.after(movementNode, kTurn, destination, 5, 0);
            }
            defenderNode = graph.after(movementNode, kApproach, destination, destination, 0);
        }
        uint8_t facing = (defenderPiece == 3 || defenderPiece == 5) ? 0 : 1;
        defenderNode = graph.after(defenderNode, kTurn, destination, facing, 0);
        defenderNode = graph.after(defenderNode, kStand, destination, destination, 0);
        // The attacker continues beside the defender branch, not after its combat node.
        graph.after(defenderNode, kCombat, destination, 0, 0);
    }

    void MoveAnimationPlan::appendAttackerCapture() {
        bool rookOrKnight = move.piece == 3 || move.piece == 5;
        if (walkReachesDestination) {
            movementNode = graph.after(movementNode, kTurn, source, rookOrKnight ? 0 : 1, 0);
        }
        movementNode = graph.after(movementNode, kApproach, source, destination, 1);
        movementNode = graph.after(movementNode, kTurn, source, rookOrKnight ? 4 : 5, 0);
        movementNode = graph.after(movementNode, kStand, source, source, 0);
        movementNode = graph.after(movementNode, kCombat, source, 1, 0);
        movementNode = graph.after(movementNode, kApproach, source, destination, 2);
    }
} // namespace animationPlan::detail
