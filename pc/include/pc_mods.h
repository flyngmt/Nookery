#ifndef PC_MODS_H
#define PC_MODS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Called once per game frame from game_main(). Runs the frame callbacks of loaded mods. */
void pc_mods_frame(void);

/* Clock offset used by the mod API. Implemented in pc/src/mods/mods_clock.c.
 * pc_mods_adjust_clock() is applied to the hardware clock in lb_rtc.c. */
void pc_mods_set_clock_offset_ms(long long milliseconds);
unsigned long long pc_mods_adjust_clock(unsigned long long ticks);

#ifdef __cplusplus
}
#endif

#endif
