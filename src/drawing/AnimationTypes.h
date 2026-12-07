// Recovered from Macintosh Battle Chess (1991).
// Animation graph, sprite, and asset data shared with the host.

#ifndef BC_ANIMATION_TYPES_H
#define BC_ANIMATION_TYPES_H

#include <stdint.h>

namespace animation {
    /* Original node numbers, not asset sequence numbers. */
    constexpr int kWalk = 1;
    constexpr int kTurn = 2;
    constexpr int kStand = 3;
    constexpr int kHalfWalk = 4;
    constexpr int kCombat = 5;
    constexpr int kTransform = 6;
    constexpr int kApproach = 7;
    constexpr int kSlide = 8;

    struct BCAnimClip {
        uint32_t first;
        uint16_t count;
    };

    struct BCAnimNode {
        uint8_t type;
        uint8_t status;
        uint8_t next;
        uint8_t parallel;
        uint8_t source;
        uint8_t dest;
        uint8_t arg;
        uint8_t pad;
    };

    struct BCAnimSprite {
        int16_t x;
        int16_t y;
        int16_t targetX;
        int16_t targetY;
        uint32_t frame;
        uint32_t order;
        uint8_t color;
        uint8_t square;
        uint8_t visible;
    };

    struct BCAnimAssets {
        void *context;
        BCAnimClip (*clip)(void *, int group, int sequence);
        const uint8_t *(*timing)(void *, int displayType, int index);
        uint32_t (*standing)(void *, uint8_t displayByte, int flat);
        void (*sound)(void *, unsigned index, unsigned color, int parameter);
        void (*fade)(void *, unsigned sprite);
        const BCAnimClip *combat[2]; /* count==0 terminates */
        const uint8_t *combatTiming[2];
        int8_t offsetX[8];
        int8_t offsetY[8];
    };
} // namespace animation

#endif
