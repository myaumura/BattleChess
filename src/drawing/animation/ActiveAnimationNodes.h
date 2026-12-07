// Native storage for the recovered four-record active animation pool.

#ifndef BC_ACTIVE_ANIMATION_NODES_H
#define BC_ACTIVE_ANIMATION_NODES_H

#include "AnimationNode.h"

namespace animation::detail {
    class ActiveAnimationNodes {
      public:
        bool full() const {
            return used == kCapacity;
        }

        int allocate();
        void append(int slot);
        void release(int slot);
        bool remove(int slot);

        int first() const {
            return head;
        }

        int next(int slot) const {
            return slots[slot].next;
        }

        AnimationNode &nodeAt(int slot) {
            return slots[slot].node;
        }

        const AnimationNode &nodeAt(int slot) const {
            return slots[slot].node;
        }

      private:
        static constexpr int kCapacity = 4;

        struct Slot {
            AnimationNode node{};
            int next = -1;
        };

        Slot slots[kCapacity];
        int pool[kCapacity] = {0, 1, 2, 3};
        int used = 0;
        int head = -1;
    };
} // namespace animation::detail

#endif
