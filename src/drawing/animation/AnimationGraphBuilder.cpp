// Based on recovered Macintosh Battle Chess animation routines.
// Allocate and link nodes in a recovered animation graph.

#include "AnimationGraphBuilder.h"
#include "../AnimationPlan.h"

namespace animationPlan::detail {
    /* Native helper (no direct original address).
     * Purpose: Allocate one bounded native script node using the original eight-byte record
     * layout. */
    uint8_t AnimationGraphBuilder::add(uint8_t type, uint8_t source, uint8_t dest, uint8_t arg) {
        if (plan.count >= 32) {
            plan.count = 33;
            return 0;
        }
        uint8_t i = plan.count++;
        plan.nodes[i] = BCAnimationNode{type, 2, 255, 255, source, dest, arg, 0};
        plan.last = i;
        return i;
    }

    /* Original: STARTANI, file offset 0x133c4.
     * Purpose: Create the root animation node. */
    uint8_t AnimationGraphBuilder::start(uint8_t type, uint8_t source, uint8_t dest, uint8_t arg) {
        plan.root = add(type, source, dest, arg);
        return plan.root;
    }

    /* Original: WAITANIM, file offset 0x131f2.
     * Purpose: Attach successor work or append it to that successor parallel chain. */
    uint8_t AnimationGraphBuilder::after(uint8_t parent, uint8_t type, uint8_t source, uint8_t dest,
                                         uint8_t arg) {
        uint8_t i = add(type, source, dest, arg);
        if (plan.count > 32)
            return i;
        if (plan.nodes[parent].next == 255)
            plan.nodes[parent].next = i;
        else {
            parent = plan.nodes[parent].next;
            while (plan.nodes[parent].parallel != 255)
                parent = plan.nodes[parent].parallel;
            plan.nodes[parent].parallel = i;
        }
        return i;
    }
} // namespace animationPlan::detail
