// Screen 10 - RPM 5

#ifndef UI_SCREEN10_H
#define UI_SCREEN10_H

#ifdef __cplusplus
extern "C" {
#endif

// SCREEN: ui_Screen10
extern void ui_Screen10_screen_init(void);
extern void ui_Screen10_screen_destroy(void);
extern lv_obj_t * ui_Screen10;
extern lv_obj_t * ui_Screen10_dashboardbutton;
extern lv_obj_t * ui_Screen10_menubutton;
extern lv_obj_t * ui_Screen10_gearnum;

// Feed the half-dial. Smooths internally and is a no-op unless Screen10 is the
// screen currently on the panel, so it is safe to call every gauge tick.
void ui_Screen10_set_rpm(uint16_t rpm);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
