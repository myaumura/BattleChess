// Recovered from Macintosh Battle Chess (1991).
// Map board coordinates, hit-test squares, and recolor piece pixels.

#ifndef BC_PRESENTATION_H
#define BC_PRESENTATION_H
#include <stdint.h>

namespace presentation {
    /* HANDLESQ 0x33ea: display-row/file hit test against original table boundaries. */
    int hitSquare(int x, int y, bool flat);
    int displayToEngine(int square);
    int engineToDisplay(int square);
    /* SHAPES2D 0xa072 -> CHANGECO 0xa450 -> byte remap helper 0x814a. */
    uint8_t pixel(uint8_t value, unsigned side);
} // namespace presentation

#endif
