#include "pc_mods.h"

#include "dolphin/os.h"

/* Offset applied to the hardware clock that drives the in-game calendar and clock.
 * Zero by default, so the game behaves exactly as before unless a mod changes it. */
static long long sClockOffsetTicks = 0;

void pc_mods_set_clock_offset_ms(long long milliseconds) {
    sClockOffsetTicks = (long long)OSMillisecondsToTicks(milliseconds);
}

unsigned long long pc_mods_adjust_clock(unsigned long long ticks) {
    if (sClockOffsetTicks < 0 && (unsigned long long)(-sClockOffsetTicks) > ticks) {
        return 0;
    }
    return ticks + (unsigned long long)sClockOffsetTicks;
}
