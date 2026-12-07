#include "drawing/HintOutline.h"
#include <cassert>

namespace {
    void checkMonochromePenPattern() {
        constexpr uint8_t kExpectedGray[6][2] = {
            {255, 255}, {255, 255}, {0, 255}, {0, 0}, {0, 255}, {0, 255},
        };
        for (unsigned pen = 2; pen <= 7; ++pen) {
            for (int x = 0; x < 512; ++x) {
                assert(hintOutline::pixelGray(pen, x) == kExpectedGray[pen - 2][x & 1]);
            }
        }
        assert(hintOutline::pixelGray(0x1c, 0) == 255);
        assert(hintOutline::pixelGray(0x1c, 1) == 255);
    }

    void checkSourceFirstTiming() {
        for (uint32_t tick = 0; tick < 40; ++tick) {
            const auto pens = hintOutline::pensAtTick(tick);
            const unsigned phase = tick / 2;
            assert(pens.from == 2 + phase % 6);
            if (phase == 0) {
                assert(!pens.to);
            } else {
                assert(pens.to == hintOutline::pensAtTick(tick - 2).from);
            }
        }
        const auto first = hintOutline::pensAtTick(0);
        const auto last = hintOutline::pensAtTick(39);
        const auto expired = hintOutline::pensAtTick(40);
        assert(first.from == 2 && first.to == 0);
        assert(last.from == 3 && last.to == 2);
        assert(!expired.from && !expired.to);
        assert(!hintOutline::pensAtTick(UINT32_MAX).from);
    }
} // namespace

int main() {
    checkMonochromePenPattern();
    checkSourceFirstTiming();
}
