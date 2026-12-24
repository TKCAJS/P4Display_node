// Screen 8 - RPM 3

#ifndef UI_SCREEN8_H
#define UI_SCREEN8_H

#ifdef __cplusplus
extern "C" {
#endif

#include "../needle_fb.h"

// SCREEN: ui_Screen8
extern void ui_Screen8_screen_init(void);
extern void ui_Screen8_screen_destroy(void);
extern lv_obj_t * ui_Screen8;
extern lv_obj_t * ui_Screen8_dashboardbutton;
extern lv_obj_t * ui_Screen8_menubutton;

// Feed the half-dial's readout, colour zones and shift light. A no-op unless Screen8 is
// the screen currently on the panel, so it is safe to call every gauge tick.
void ui_Screen8_set_rpm(uint16_t rpm);

// Needle geometry, for needle_fb.c.
extern const needle_fb_dial_t ui_Screen8_dial;

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
