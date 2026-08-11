// Quadrant Gauge Component — see ui_comp_quadrant_gauge.h

#include "../ui.h"
#include "ui_scale.h"   /* 1.25x layout scale for the 1024x600 panel */
#include "ui_comp_quadrant_gauge.h"
#include <math.h>

#ifndef DISPLAY_WIDTH
#define DISPLAY_WIDTH  800
#endif
#ifndef DISPLAY_HEIGHT
#define DISPLAY_HEIGHT 480
#endif

#define DEG_TO_RAD_F  0.0174532925f
#define R (UI_QUAD_GAUGE_SIZE / 2)     // dial radius, local coords of `cont`

// value -> angle fraction, 0 at rot_deg and 1 at rot_deg+range_deg. Shared by
// the needle and the blip so they always agree on where a value sits.
static float value_frac(const ui_quadrant_gauge_t * g, int32_t value)
{
    const float t = (float)(value - g->min_v) / (float)(g->max_v - g->min_v);
    return g->reverse ? 1.0f - t : t;
}

// Point `g->needle` at `value`'s angle, re-based onto its own bounding box —
// see the long note in ui_Screen6.c: anchoring the line to the dial container
// instead invalidates the whole dial on every move.
static void needle_point_at(ui_quadrant_gauge_t * g, int32_t value)
{
    const float a = (g->rot_deg + g->range_deg * value_frac(g, value)) * DEG_TO_RAD_F;

    const int32_t tip_x = R + (int32_t)lroundf(cosf(a) * g->needle_len);
    const int32_t tip_y = R + (int32_t)lroundf(sinf(a) * g->needle_len);

    const int32_t min_x = LV_MIN(tip_x, R);
    const int32_t min_y = LV_MIN(tip_y, R);

    // Scaled here rather than by ui_scale.h — lv_line_set_points() keeps the
    // caller's array instead of copying it, so it can't be shimmed through a
    // temporary. Same pattern as ui_Screen6.c / ui_Screen8.c's needles.
    g->needle_pts[0].x = ui_s(R) - ui_s(min_x);
    g->needle_pts[0].y = ui_s(R) - ui_s(min_y);
    g->needle_pts[1].x = ui_s(tip_x) - ui_s(min_x);
    g->needle_pts[1].y = ui_s(tip_y) - ui_s(min_y);

    lv_line_set_points(g->needle, g->needle_pts, 2);
    lv_obj_set_pos(g->needle, min_x, min_y);
}

ui_quadrant_gauge_t ui_quadrant_gauge_create(lv_obj_t * parent, bool mirror,
                                             int32_t min_val, int32_t max_val, int32_t major_step,
                                             const char * caption, bool with_blip)
{
    ui_quadrant_gauge_t g = { 0 };
    g.min_v      = min_val;
    g.max_v      = max_val;
    g.radius     = R;
    g.needle_len = (int16_t)(R * 0.75f) - 15;
    g.range_deg  = 90;
    // Non-mirror sweeps up->right (270 deg -> 360 deg) as its own rotation
    // goes; mirror sweeps left->up (180 deg -> 270 deg). To make BOTH read
    // "flat at min, upright at max" despite that difference, non-mirror's
    // value-to-angle mapping is reversed (see value_frac) — mirror's
    // rotation already lands min on the flat/left side, so it needs none.
    g.rot_deg    = mirror ? 180 : 270;
    g.reverse    = !mirror;

    // Pivot container: zero padding so every child's local coords run
    // (0,0)-(SIZE,SIZE) with the pivot dead centre at (R,R), exactly like
    // Screen8's `cont`. Centred on the *screen*, offset out to the target
    // corner — simpler and less error-prone than reasoning about which way
    // a corner-alignment offset points.
    const int32_t dx = mirror ? (DISPLAY_WIDTH / 2 - UI_QUAD_GAUGE_PIVOT_X)
                              : (UI_QUAD_GAUGE_PIVOT_X - DISPLAY_WIDTH / 2);
    const int32_t dy = DISPLAY_HEIGHT / 2 - UI_QUAD_GAUGE_PIVOT_Y;

    g.cont = lv_obj_create(parent);
    lv_obj_set_size(g.cont, UI_QUAD_GAUGE_SIZE, UI_QUAD_GAUGE_SIZE);
    lv_obj_align(g.cont, LV_ALIGN_CENTER, dx, dy);
    lv_obj_remove_flag(g.cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(g.cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(g.cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(g.cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Face: a dark disc behind the ticks, so the quadrant reads as a sunken
    // instrument rather than marks floating on the screen background.
    lv_obj_t * face = lv_obj_create(g.cont);
    lv_obj_set_size(face, UI_QUAD_GAUGE_SIZE, UI_QUAD_GAUGE_SIZE);
    lv_obj_set_pos(face, 0, 0);
    lv_obj_remove_flag(face, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(face, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(face, lv_color_hex(UI_QUAD_GAUGE_C_FACE_HI), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(face, lv_color_hex(UI_QUAD_GAUGE_C_FACE_LO), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(face, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(face, lv_color_hex(UI_QUAD_GAUGE_C_RIM), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(face, 2, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Dial: ticks, labels and (later) coloured zone sections, all driven by
    // the same rotation/range as the needle so everything lines up.
    int32_t span   = max_val - min_val;
    int32_t majors  = span / major_step;   // number of major intervals
    g.scale = lv_scale_create(g.cont);
    lv_obj_set_size(g.scale, UI_QUAD_GAUGE_SIZE, UI_QUAD_GAUGE_SIZE);
    lv_obj_set_pos(g.scale, 0, 0);
    lv_obj_remove_flag(g.scale, LV_OBJ_FLAG_CLICKABLE);
    lv_scale_set_mode(g.scale, LV_SCALE_MODE_ROUND_INNER);
    // Swapping the range args when reversed flips tick/label/section angles
    // to match value_frac() — lv_map() (LVGL's linear interpolation, used
    // throughout lv_scale) is verified to handle a min>max range correctly,
    // this isn't relying on undefined behaviour.
    lv_scale_set_range(g.scale, g.reverse ? max_val : min_val, g.reverse ? min_val : max_val);
    lv_scale_set_total_tick_count(g.scale, majors * UI_QUAD_GAUGE_MINORS_PER_MAJOR + 1);
    lv_scale_set_major_tick_every(g.scale, UI_QUAD_GAUGE_MINORS_PER_MAJOR);
    lv_scale_set_angle_range(g.scale, g.range_deg);
    lv_scale_set_rotation(g.scale, g.rot_deg);
    lv_scale_set_label_show(g.scale, true);

    lv_obj_set_style_bg_opa(g.scale, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(g.scale, lv_color_hex(UI_QUAD_GAUGE_C_MINOR), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(g.scale, UI_QUAD_GAUGE_ARC_W, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(g.scale, lv_color_hex(UI_QUAD_GAUGE_C_MAJOR), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(g.scale, 4, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_length(g.scale, 14, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(g.scale, lv_color_hex(UI_QUAD_GAUGE_C_LABEL), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(g.scale, &lv_font_montserrat_20, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_radial(g.scale, UI_QUAD_GAUGE_LABEL_PAD, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(g.scale, lv_color_hex(UI_QUAD_GAUGE_C_MINOR), LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(g.scale, 2, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_length(g.scale, 8, LV_PART_ITEMS | LV_STATE_DEFAULT);

    // Hub over the pivot — a rivet where the needle roots, like a real gauge.
    lv_obj_t * hub = lv_obj_create(g.cont);
    lv_obj_set_size(hub, UI_QUAD_GAUGE_HUB_D, UI_QUAD_GAUGE_HUB_D);
    lv_obj_align(hub, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(hub, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(hub, lv_color_hex(0x9AA2B4), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(hub, lv_color_hex(0x30353F), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(hub, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(hub, lv_color_hex(0x1A1D24), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(hub, 2, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Needle line — created here, but NOT positioned: lv_line stores the
    // pointer it's given rather than copying it, and `g` is still a local
    // temporary at this point (its final address is the global the caller
    // assigns the return value to). The caller must call
    // ui_quadrant_gauge_set_value() once, right after that assignment, to
    // establish the first position against a stable address.
    g.needle = lv_line_create(g.cont);
    lv_obj_set_style_line_width(g.needle, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(g.needle, lv_color_hex(UI_QUAD_GAUGE_C_NEEDLE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_rounded(g.needle, true, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Caption, parked outside the dial and clear of the ticks. Anchored to
    // the outer edge on the side away from the pivot (right for the
    // bottom-left dial, left for the mirrored one), vertically centred on
    // the visible arc's own span (local y 0..R, i.e. R/2 above the pivot).
    const lv_align_t label_align = mirror ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID;
    const int32_t label_dx = mirror ? 96 : -116;   // moved toward centre from the +-24 base: 40, 60, then 20/10, then 10 (both), then 10 (Temp)
    const int32_t label_dy = -(R / 2);

    lv_obj_t * cap = lv_label_create(g.cont);
    lv_label_set_text(cap, caption);
    lv_obj_align(cap, label_align, label_dx, label_dy);
    lv_obj_set_style_text_color(cap, lv_color_hex(UI_QUAD_GAUGE_C_CAPTION), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(cap, &lv_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Target marker: a dot riding the track radius, drawn after the scale so
    // it sits on top. Safe to position immediately (unlike the needle) —
    // lv_obj_align copies the offset into the object's own state rather than
    // retaining a pointer back into `g`.
    if (with_blip) {
        g.blip = lv_obj_create(g.cont);
        lv_obj_remove_flag(g.blip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(g.blip, UI_QUAD_GAUGE_BLIP_D, UI_QUAD_GAUGE_BLIP_D);
        lv_obj_set_style_radius(g.blip, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(g.blip, lv_color_hex(UI_QUAD_GAUGE_C_BLIP), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(g.blip, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(g.blip, lv_color_hex(UI_QUAD_GAUGE_C_FACE_LO), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(g.blip, 3, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_pad_all(g.blip, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        ui_quadrant_gauge_set_blip(&g, min_val);
    }

    return g;
}

void ui_quadrant_gauge_set_value(const ui_quadrant_gauge_t * g, int32_t value)
{
    if (!g || !g->needle) return;
    if (value < g->min_v) value = g->min_v;
    if (value > g->max_v) value = g->max_v;

    needle_point_at((ui_quadrant_gauge_t *)g, value);
}

void ui_quadrant_gauge_set_blip(const ui_quadrant_gauge_t * g, int32_t value)
{
    if (!g || !g->blip) return;
    if (value < g->min_v) value = g->min_v;
    if (value > g->max_v) value = g->max_v;

    const float rad = (g->rot_deg + g->range_deg * value_frac(g, value)) * DEG_TO_RAD_F;
    const int32_t track_r = R - UI_QUAD_GAUGE_ARC_W / 2;
    lv_obj_align(g->blip, LV_ALIGN_CENTER, (int32_t)lroundf(cosf(rad) * track_r),
                                           (int32_t)lroundf(sinf(rad) * track_r));
}

void ui_quadrant_gauge_set_zones(const ui_quadrant_gauge_t * g_in, int32_t b1, int32_t b2, int32_t b3,
                                 const uint32_t colors[4])
{
    if (!g_in || !g_in->scale) return;
    ui_quadrant_gauge_t * g = (ui_quadrant_gauge_t *)g_in;   // stable address — see header note

    const int32_t bounds[5] = { g->min_v, b1, b2, b3, g->max_v };
    for (int i = 0; i < 4; i++) {
        if (!g->zone[i]) {
            g->zone[i] = lv_scale_add_section(g->scale);
            lv_style_init(&g->zone_style[i]);
        }
        lv_scale_section_set_range(g->zone[i], bounds[i], bounds[i + 1]);
        lv_style_set_line_color(&g->zone_style[i], lv_color_hex(colors[i]));
        lv_style_set_line_width(&g->zone_style[i], UI_QUAD_GAUGE_ARC_W);
        lv_scale_section_set_style(g->zone[i], LV_PART_MAIN, &g->zone_style[i]);
    }
}
