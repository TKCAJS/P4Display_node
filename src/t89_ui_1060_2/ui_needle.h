// Needle motion shared by the LVGL-drawn rev-counter dials (Screen6, 9, 10).
// Screen8 is drawn by needle_fb.c and shares only the easing.
//
// The app side only says where the needle should be; the needle itself is
// eased and moved once per display refresh, from LVGL's own refresh event, so
// its frame rate and pacing do not depend on how often loop() gets round.

#ifndef UI_NEEDLE_H
#define UI_NEEDLE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

// One step of the needle's inertia: where a needle at `rpm` is `dt_us` later.
float ui_needle_ease(float rpm, float target, int64_t dt_us);

// Hook the needle to the default display. Call once, after the screens exist.
void ui_needle_init(void);

// Latest RPM reading. Cheap; call as often as readings are available, under the
// LVGL lock.
void ui_needle_set_target(uint16_t rpm);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
