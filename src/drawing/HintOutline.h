// Recovered from Macintosh Battle Chess (1991).
// Select the hint outline pens and map patterned pen pixels to grayscale.

#ifndef BC_HINT_OUTLINE_H
#define BC_HINT_OUTLINE_H

#include <cstdint>

namespace hintOutline {
    // Pen zero means redraw without an outline.
    struct Pens {
        unsigned from;
        unsigned to;
    };

    Pens pensAtTick(uint32_t elapsedTicks);
    uint8_t pixelGray(unsigned pen, int logicalX);
} // namespace hintOutline

#endif
