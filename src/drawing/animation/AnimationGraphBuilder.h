// Based on recovered Macintosh Battle Chess animation routines.
// Allocate and link nodes in a recovered animation graph.

#ifndef BC_ANIMATION_GRAPH_BUILDER_H
#define BC_ANIMATION_GRAPH_BUILDER_H

#include <stdint.h>

namespace animationPlan {
    struct BCAnimationPlan;
}

namespace animationPlan::detail {
    class AnimationGraphBuilder {
      public:
        explicit AnimationGraphBuilder(BCAnimationPlan &plan) : plan(plan) {
        }

        uint8_t start(uint8_t type, uint8_t source, uint8_t dest, uint8_t arg);
        uint8_t after(uint8_t parent, uint8_t type, uint8_t source, uint8_t dest, uint8_t arg);

      private:
        uint8_t add(uint8_t type, uint8_t source, uint8_t dest, uint8_t arg);

        BCAnimationPlan &plan;
    };
} // namespace animationPlan::detail

#endif
