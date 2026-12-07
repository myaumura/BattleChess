// Based on recovered Macintosh Battle Chess animation routines.
// Build the ordinary-move choreography in the original node order.

#ifndef BC_MOVE_ANIMATION_PLAN_H
#define BC_MOVE_ANIMATION_PLAN_H

#include "AnimationGraphBuilder.h"
#include "Game.h"

namespace animationPlan::detail {
    class MoveAnimationPlan {
      public:
        MoveAnimationPlan(BCAnimationPlan &plan, const uint8_t *board, game::BCMove move,
                          uint8_t source, uint8_t destination);
        void build();

      private:
        void beginMovement();
        void appendPath();
        void prepareDefenderWhenClose();
        void prepareDefender(uint8_t defenderPiece);
        void appendAttackerCapture();
        void restoreFacing(bool sideFlag);

        AnimationGraphBuilder graph;
        const uint8_t *board;
        game::BCMove move;
        uint8_t source;
        uint8_t destination;
        uint8_t pathSquare;
        int16_t stepsUntilCombat;
        uint8_t direction = 0;
        uint8_t knightDirection = 0;
        uint8_t movementNode = 0;
        bool walkReachesDestination = true;
    };
} // namespace animationPlan::detail

#endif
