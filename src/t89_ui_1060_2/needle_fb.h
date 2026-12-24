// Direct needle: a dial needle drawn outside LVGL, in step with the panel.
//
// While a dial that uses it is on screen, LVGL paints into a background buffer
// instead of the framebuffers. A task woken by every panel refresh then builds
// each frame from that picture: copy whatever LVGL changed, restore the pixels
// under the old needle, draw the new one, swap. The needle therefore costs its
// own few thousand pixels rather than a re-render of the dial beneath it, and
// keeps moving while LVGL is busy with something else.
//
// Every other screen keeps the ordinary flush path in lvgl_glue.c.

#ifndef NEEDLE_FB_H
#define NEEDLE_FB_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "needle_raster.h"

typedef struct {
    lv_obj_t ** screen;             // the screen this dial is on
    needle_mount_t mount;
    // The needle in normal, amber and redline colours: ARGB8888, pointing right,
    // turning about pivot_x/pivot_y in its own pixels. All the same size; repeat
    // one image if it does not change.
    const lv_image_dsc_t * image[3];
    float pivot_x, pivot_y;
    float rot_deg;      // angle at 0 RPM, clockwise from 3 o'clock
    float sweep_deg;    // travel from 0 to RPM_GAUGE_MAX
} needle_fb_dial_t;

// Call once under the LVGL lock, after ui_init(). False if out of memory, in
// which case the dials that rely on this show no needle.
bool needle_fb_init(void);

// Latest RPM reading. Needs no lock.
void needle_fb_set_target(uint16_t rpm);

// Needle inertia as a time constant: lower is snappier, higher is smoother.
void needle_fb_set_tau_ms(int ms);
int  needle_fb_get_tau_ms(void);

// From LVGL's flush callback: takes the area if the direct needle is showing,
// otherwise returns false and the caller flushes as usual.
bool needle_fb_flush(const lv_area_t * area, const uint16_t * px, bool last);

// Frames drawn since the last call. late counts frames that missed at least
// one panel refresh while the needle was moving.
typedef struct {
    uint32_t frames, late;
    uint32_t work_avg_us, work_max_us, gap_max_us;
} needle_fb_stats_t;
void needle_fb_take_stats(needle_fb_stats_t * out);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
