// Native storage for the recovered four-record active animation pool.

#include "ActiveAnimationNodes.h"

namespace animation::detail {
    int ActiveAnimationNodes::allocate() {
        int slot = pool[used++];
        slots[slot].next = -1;
        return slot;
    }

    /* Native helper (no direct original address).
     * Purpose: Append an active record in ACTIVATE order (file offset 0x134cc). */
    void ActiveAnimationNodes::append(int slot) {
        int *link = &head;
        while (*link >= 0)
            link = &slots[*link].next;
        *link = slot;
        slots[slot].next = -1;
    }

    void ActiveAnimationNodes::release(int slot) {
        pool[--used] = slot;
    }

    /* Keep the removed slot's next link for HANDLEAL (0x14048) traversal.
     * Activating a successor may reuse the slot and overwrite that link. */
    bool ActiveAnimationNodes::remove(int slot) {
        int *link = &head;
        while (*link >= 0 && *link != slot)
            link = &slots[*link].next;
        if (*link < 0)
            return false;
        *link = slots[slot].next;
        release(slot);
        return true;
    }
} // namespace animation::detail
