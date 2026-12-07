// Recovered from Macintosh Battle Chess (1991).
// Advance recovered animation graphs, sprite motion, and timing events.

#include "Animation.h"
#include <string.h>

namespace animation {
    /* Original: LINECCFW, file offset 0x130ce.
     * Purpose: Interpolate one coordinate with signed word truncation and rounding. */
    int16_t coordinate(int16_t start, int16_t end, int16_t steps, int16_t step) {
        int16_t delta = (int16_t)(end - start);
        if (!steps)
            return start;
        int16_t remainder =
            (int16_t)((delta % steps) * step + (delta < 0 ? -steps / 2 : steps / 2));
        return (int16_t)(start + (delta / steps) * step + remainder / steps);
    }

    /* Native helper (no direct original address).
     * Purpose: Initialize native scheduler storage and the original four-record pool layout. */
    void reset(BCAnimation *animation) {
        *animation = BCAnimation{};
        for (auto &node : animation->nodes)
            node.next = node.parallel = 255;
        memset(animation->spriteAt, 255, sizeof(animation->spriteAt));
    }

    /* Original: ACTIVATE, file offset 0x134cc.
     * Purpose: Prepare animation node, append it, and activate linked parallel work. */
    int activate(BCAnimation *animation, unsigned index) {
        auto &activeNodes = animation->activeNodes;
        if (index >= 32 || activeNodes.full()) {
            animation->error = 1;
            return -1;
        }
        BCAnimNode *node = &animation->nodes[index];
        unsigned source = node->source;
        if (source >= 64 || animation->spriteAt[source] >= 32 || node->type < 1 || node->type > 8) {
            animation->error = 1;
            return -1;
        }
        int slot = activeNodes.allocate();
        using Preparation = detail::AnimationNode::Preparation;
        Preparation preparation = activeNodes.nodeAt(slot).prepare(animation, index);
        if (preparation == Preparation::invalid) {
            animation->error = 1;
            return -1;
        }
        if (preparation == Preparation::ready)
            activeNodes.append(slot);
        if (node->parallel != 255)
            activate(animation, node->parallel);
        if (preparation == Preparation::skipped) {
            node->status = 0;
            activeNodes.release(slot);
            if (node->next != 255)
                activate(animation, node->next);
        }
        return animation->error ? -1 : 0;
    }

    /* Original: HANDLEAL, file offset 0x14048.
     * Purpose: Advance active nodes once per six ticks, preserving pool-reuse traversal. */
    int step(BCAnimation *animation, uint32_t ticks) {
        if (animation->error)
            return -1;
        if ((int32_t)(ticks - animation->previousTicks) < 6)
            return 0;
        animation->previousTicks = ticks;
        auto &activeNodes = animation->activeNodes;
        if (activeNodes.first() < 0)
            return 1;
        for (int slot = activeNodes.first(); slot >= 0; slot = activeNodes.next(slot)) {
            auto &active = activeNodes.nodeAt(slot);
            if (active.advance(animation)) {
                unsigned node = active.index();
                animation->nodes[node].status = 0;
                if (!activeNodes.remove(slot))
                    animation->error = 1;
                if (animation->nodes[node].next != 255)
                    activate(animation, animation->nodes[node].next);
            }
            if (animation->error)
                return -1;
        }
        return 0;
    }

    int BCAnimation::activeNodeType() const {
        int first = activeNodes.first();
        return first < 0 ? 0 : activeNodes.nodeAt(first).nodeType();
    }
} // namespace animation
