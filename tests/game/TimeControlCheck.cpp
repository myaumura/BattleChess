#include "TimeControl.h"
#include <assert.h>
#include <stdio.h>

/* Native recovery check; no original entry point. Assert SETLEVEL/SETTIME
 * boundaries from file offsets 0x6838/0x381e, including the three-second floor. */
int main() {
    timeControl::BCThinkingTime time = {0, 6};
    assert(timeControl::selectLevel(&time, 0) && time.seconds == 6);
    for (unsigned level = 1; level <= 9; ++level) {
        assert(timeControl::selectLevel(&time, level));
        assert(time.level == level && time.seconds == (5 << (level - 1)));
    }
    assert(!timeControl::selectLevel(&time, 10));
    assert(!timeControl::selectLevel(&time, 255));
    assert(time.level == 9 && time.seconds == 1280);
    assert(timeControl::dialogMinutes(&time) == 21);
    timeControl::setMinutes(&time, -10);
    assert(time.level == 10 && time.seconds == 60);
    timeControl::setMinutes(&time, 0);
    assert(time.seconds == 60);
    timeControl::setMinutes(&time, 17);
    assert(time.seconds == 1020);
    timeControl::setMinutes(&time, 10001);
    assert(time.seconds == 600000);
    time.seconds = 6;
    assert(timeControl::dialogMinutes(&time) == 1 && time.seconds == 60);
    time.seconds = 2;
    assert(timeControl::searchSeconds(&time) == 3);
    time.seconds = 60;
    assert(timeControl::searchSeconds(&time) == 60);
    puts("Original level budgets, custom-minute clamp and search floor passed");
}
