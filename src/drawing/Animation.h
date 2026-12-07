// Recovered from Macintosh Battle Chess (1991).
// Advance recovered animation graphs, sprite motion, and timing events.

#ifndef BC_ANIMATION_H
#define BC_ANIMATION_H

#include "AnimationTypes.h"
#include "animation/ActiveAnimationNodes.h"

namespace animation {
    class BCAnimation {
      public:
        BCAnimAssets assets;
        BCAnimNode nodes[32];
        BCAnimSprite sprites[32];
        uint8_t board[64];
        uint8_t spriteAt[64];
        int16_t anchorsX[64];
        int16_t anchorsY[8];
        uint32_t previousTicks;
        uint32_t order;
        uint8_t flat;

        // Node type at the front of the active list, or zero when it is empty.
        int activeNodeType() const;

      private:
        detail::ActiveAnimationNodes activeNodes;
        uint8_t combatState;
        uint8_t error;

        friend class detail::AnimationNode;
        friend void reset(BCAnimation *a);
        friend int activate(BCAnimation *a, unsigned node);
        friend int step(BCAnimation *a, uint32_t ticks);
    };
    /* Caller fills assets/nodes/board/sprites/spriteAt/anchors after reset. */
    void reset(BCAnimation *a);
    int activate(BCAnimation *a, unsigned node);
    /* 1 only on a scheduler pass that begins with no active nodes; -1 invalid data. */
    int step(BCAnimation *a, uint32_t ticks);
    int16_t coordinate(int16_t start, int16_t end, int16_t n, int16_t k);
} // namespace animation

#endif
