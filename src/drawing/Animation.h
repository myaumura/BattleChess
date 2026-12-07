// Recovered from Macintosh Battle Chess (1991).
// Advance recovered animation graphs, sprite motion, and timing events.

#ifndef BC_ANIMATION_H
#define BC_ANIMATION_H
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
        uint8_t type, status, next, parallel, source, dest, arg, pad;
    };
    struct BCAnimSprite {
        int16_t x, y, targetX, targetY;
        uint32_t frame, order;
        uint8_t color, square, visible;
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
        int8_t offsetX[8], offsetY[8];
    };
    struct BCAnimActive {
        BCAnimClip clip;
        const uint8_t *timing;
        const BCAnimClip *combat;
        int16_t sx, sy, tx, ty, turn;
        uint16_t frame;
        uint8_t node, type, sprite, delay, n, k, orientation, target, typeId, side, whole, started,
            finished;
        int next;
    };
    struct BCAnimation {
        BCAnimAssets assets;
        BCAnimNode nodes[32];
        BCAnimSprite sprites[32];
        uint8_t board[64], spriteAt[64];
        int16_t anchorsX[64], anchorsY[8];
        BCAnimActive active[4];
        int pool[4], used, head;
        uint32_t previousTicks, order;
        uint8_t flat, combatState, error;
    };
    /* Caller fills assets/nodes/board/sprites/spriteAt/anchors after reset. */
    void reset(BCAnimation *a);
    int activate(BCAnimation *a, unsigned node);
    /* 1 only on a scheduler pass that begins with no active nodes; -1 invalid data. */
    int step(BCAnimation *a, uint32_t ticks);
    int16_t coordinate(int16_t start, int16_t end, int16_t n, int16_t k);
} // namespace animation

#endif
