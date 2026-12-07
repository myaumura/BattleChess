// Recovered from Macintosh Battle Chess (1991).
// Traverse the original opening book using move ordinals.

#ifndef BC_BOOK_H
#define BC_BOOK_H
#include <stddef.h>
#include <stdint.h>

namespace openingBook {
    /* ALLCANM1.data offset 0x24fad, length 32000. History entries MUST be
     * zero-based ordinals in the original INITMOVG/sub_0000d372 order.
     * Returns 1 and an ordinal, or 0 for exhausted/invalid book. No search fallback.
     * RNG state is the original uint32 LCG state, advanced only on success. */
    int move(const uint8_t *book, size_t length, const uint8_t *history, size_t plies,
             uint32_t *randomState, uint8_t *ordinal);
} // namespace openingBook

#endif
