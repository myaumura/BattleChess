// Recovered from Macintosh Battle Chess (1991).
// Select the hint outline pens and map patterned pen pixels to grayscale.

#include "drawing/HintOutline.h"

namespace {
    constexpr unsigned kTicksPerPhase = 2;
    constexpr unsigned kPhaseCount = 20;
    constexpr unsigned kFirstPen = 2;
    constexpr unsigned kPenCount = 6;
} // namespace

namespace hintOutline {
    /* Original PRINTHIN, file offset 0x66d0; DELAYB 0x7684 / TickCount 0x86b8.
     * Purpose: Twenty source-first phases, two ticks each; the destination retains
     * the previous phase while the source displays the next. Then clear both. */
    Pens pensAtTick(uint32_t elapsedTicks) {
        const unsigned phase = elapsedTicks / kTicksPerPhase;
        if (phase >= kPhaseCount) {
            return {0, 0};
        }
        const unsigned from = kFirstPen + phase % kPenCount;
        const unsigned to = phase == 0 ? 0 : kFirstPen + (phase - 1) % kPenCount;
        return {from, to};
    }

    /* Original SETAPEN 0xbec4 / DRAWBUFD 0xbe32, monochrome LUT file 0x855c.
     * Purpose: Convert a repeated pen nibble to its addressed two-bit pixel, then
     * map only state 1 to black. States 0,2,3 are opaque white in the screen buffer.
     * Pixel masks at A5 globals 0xfed53 are c0,30,0c,03; phase uses absolute x. */
    uint8_t pixelGray(unsigned pen, int logicalX) {
        const unsigned pixel = (pen >> ((logicalX & 1) ? 0 : 2)) & 3;
        return pixel == 1 ? 0 : 255;
    }
} // namespace hintOutline
