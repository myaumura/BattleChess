// Recovered from Macintosh Battle Chess (1991).
// State and handlers for one active animation node.

#ifndef BC_ANIMATION_NODE_H
#define BC_ANIMATION_NODE_H

#include "../AnimationTypes.h"

namespace animation {
    class BCAnimation;
}

namespace animation::detail {
    class AnimationNode {
      public:
        enum class Preparation {
            ready,
            skipped,
            invalid,
        };

        Preparation prepare(BCAnimation *animation, unsigned index);
        int advance(BCAnimation *animation);

        unsigned index() const {
            return nodeIndex;
        }

        int nodeType() const {
            return type;
        }

      private:
        bool prepareNode(BCAnimation *animation, const BCAnimNode *node);
        bool skipFlatNode(BCAnimation *animation, const BCAnimNode *node);
        bool prepareWalk(BCAnimation *animation, BCAnimSprite *sprite, unsigned destination,
                         bool halfOrientations);
        bool prepareApproach(BCAnimation *animation, BCAnimSprite *sprite, const BCAnimNode *node,
                             bool halfOrientations);
        bool prepareStand(BCAnimation *animation, unsigned source, unsigned destination);

        static BCAnimClip resolveClip(BCAnimation *animation, int group, int sequence);
        static const uint8_t *resolveTiming(BCAnimation *animation, int type, int index);
        int timed(BCAnimation *animation);
        int handleStand(BCAnimation *animation, BCAnimSprite *sprite);
        int handleCombat(BCAnimation *animation, BCAnimSprite *sprite);
        int handleTurn(BCAnimation *animation, BCAnimSprite *sprite);
        int handleTransform(BCAnimation *animation, BCAnimSprite *sprite);
        int handleMotion(BCAnimation *animation, BCAnimSprite *sprite);

        BCAnimClip clip;
        const uint8_t *timingStream;
        const BCAnimClip *combat;
        int16_t sx;
        int16_t sy;
        int16_t tx;
        int16_t ty;
        int16_t turn;
        uint16_t frame;
        uint8_t nodeIndex;
        uint8_t type;
        uint8_t spriteIndex;
        uint8_t delay;
        uint8_t n;
        uint8_t k;
        uint8_t orientation;
        uint8_t target;
        uint8_t typeId;
        uint8_t side;
        uint8_t whole;
        uint8_t started;
        uint8_t finished;
    };
} // namespace animation::detail

#endif
