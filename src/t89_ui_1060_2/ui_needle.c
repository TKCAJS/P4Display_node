#include "ui_needle.h"
#include "ui.h"
#include "esp_timer.h"
#include <math.h>
#include <stdbool.h>

// Time constant of the needle's inertia. Long enough to soften the 20 ms steps
// of the CAN RPM broadcast, short enough not to read as lag.
#define NEEDLE_TAU_US   30000.0f
#define FRAME_US        16000       // assumed step for the first frame after a rest
#define MAX_STEP_US     100000      // a longer gap is a stall, not motion

static float   target_rpm = 0.0f;
static float   needle_rpm = 0.0f;   // eased, trails target_rpm
static int64_t last_us    = 0;
static bool    moving     = false;

typedef void (*needle_move_t)(float rpm);

// The dial on the panel, or NULL. Only that one is ever moved: repainting a
// needle nobody can see just burns framebuffer bandwidth.
static needle_move_t active_dial(void)
{
    const lv_obj_t * scr = lv_screen_active();
    if(scr == NULL)        return NULL;
    if(scr == ui_Screen6)  return ui_Screen6_move_needle;
    if(scr == ui_Screen9)  return ui_Screen9_move_needle;
    if(scr == ui_Screen10) return ui_Screen10_move_needle;
    return NULL;
}

float ui_needle_ease(float rpm, float target, int64_t dt_us)
{
    if(dt_us > MAX_STEP_US) dt_us = MAX_STEP_US;
    rpm += (target - rpm) * (1.0f - expf(-(float)dt_us / NEEDLE_TAU_US));
    return (fabsf(target - rpm) < 5.0f) ? target : rpm;
}

// Runs at the start of every refresh, before LVGL collects the dirty areas, so
// the move is painted in this same frame. Invalidating here also re-arms the
// refresh timer, which keeps frames coming for as long as the needle moves.
static void refr_start_cb(lv_event_t * e)
{
    (void)e;
    const needle_move_t move = active_dial();
    if(move == NULL) return;

    const int64_t now = esp_timer_get_time();
    needle_rpm = ui_needle_ease(needle_rpm, target_rpm, moving ? now - last_us : FRAME_US);
    last_us    = now;
    moving     = (needle_rpm != target_rpm);

    move(needle_rpm);
}

void ui_needle_init(void)
{
    lv_display_add_event_cb(lv_display_get_default(), refr_start_cb, LV_EVENT_REFR_START, NULL);
}

void ui_needle_set_target(uint16_t rpm)
{
    target_rpm = (float)LV_MIN(rpm, RPM_GAUGE_MAX);

    if(active_dial() == NULL) {
        // No dial showing: keep up, so the next one opens at the current RPM.
        needle_rpm = target_rpm;
        moving     = false;
    }
    else if(needle_rpm != target_rpm) {
        // LVGL pauses its refresh timer when nothing is dirty; wake it.
        lv_timer_resume(lv_display_get_refr_timer(NULL));
    }
}
