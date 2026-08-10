// Screen 10 - RPM 5: the Screen8 half-dial, pulled up so the top of the arc
// sits at the top of the panel instead of leaving an 80 px gap there.
//
// Same orientation as Screen8 in every other respect — pivot on the bottom
// edge, needle rising up through the dial, 0 RPM on the left sweeping
// clockwise to the redline on the right. Pulling the dial up shrinks that top
// gap (just enough left for a slimmed-down shift bar) and, more usefully,
// brings screen centre closer to the open "throat" between the pivot and the
// ticks that Screen8 uses for its digital readout. That's where the big
// gear-position digit goes instead: created after the needle so it paints
// over it, and at RPM values where the needle swings anywhere near vertical
// it visibly cuts across the shaft. The numeric RPM readout that used to live
// there moves down-left into the black pocket outside the dial's face.
//
// Same widget budget/technique as Screen8: lv_scale for the dial, an lv_line
// for the needle, no draw layers.

#include "ui.h"
#include "ui_scale.h"   /* 1.25x layout scale for the 1024x600 panel */
#include <math.h>

#define PANEL_H         510
#define DIAL_SIZE       800                 // = panel width; radius is the half
#define DIAL_R          (DIAL_SIZE / 2)
// Screen8 uses +PANEL_H/2 (pivot on the bottom edge, 80 px gap above the
// dome). Pulling the pivot up by 40 px halves that gap to 40 px — just enough
// for a slimmed shift bar — and brings the open middle of the dial (where the
// gear digit goes) close to true screen centre.
#define DIAL_Y_OFFSET   (PANEL_H / 2 - 40)
#define DIAL_ROT_DEG    180                 // 0 RPM at 9 o'clock ...
#define DIAL_SWEEP_DEG  180                 // ... sweeping clockwise to 3 o'clock

#define NEEDLE_LEN      310                 // pivot -> tip, stops inside the labels
#define NEEDLE_WIDTH    8

#define DEG2RAD         0.017453292f

lv_obj_t * ui_Screen10;
lv_obj_t * ui_Screen10_dashboardbutton = NULL;
lv_obj_t * ui_Screen10_menubutton = NULL;
lv_obj_t * ui_Screen10_gearnum = NULL;

static lv_obj_t * dial_needle   = NULL;
static lv_obj_t * dial_readout  = NULL;
static lv_obj_t * dial_shiftbar = NULL;

// lv_line keeps the pointer it is given rather than copying, so this must
// outlive every set_points() call.
static lv_point_precise_t needle_points[2];

// Dial state, all reset by ui_Screen10_screen_init().
static float   needle_rpm   = 0.0f;         // smoothed, trails the raw value
static int32_t needle_a10   = INT32_MIN;    // last drawn angle, tenths of a degree
static int32_t needle_zone  = -1;           // 0 = silver, 1 = amber, 2 = red
static int32_t shown_rpm    = INT32_MIN;
static bool    shift_lit    = false;

static lv_style_t style_redline_arc;
static lv_style_t style_redline_major;
static lv_style_t style_redline_minor;

// Thousands, one entry per major tick — 8 majors for 29 ticks at
// major_tick_every 4. Same scale as Screen8.
static const char * tick_labels[] = {"0", "2", "4", "6", "8", "10", "12", "14", NULL};

static lv_color_t zone_color(int32_t zone)
{
    return (zone == 2) ? lv_color_hex(0xFF2A2A)
           : (zone == 1) ? lv_color_hex(0xFFB020)
           : lv_color_hex(0xE8E8F0);
}

// Point the needle at `rpm`, re-basing it on its own bounding box before
// placing it — see the long note in ui_Screen6.c: anchoring the line to the
// dial instead invalidates the whole 800x800 circle on every move.
static void needle_point_at(float rpm)
{
    const float a  = (DIAL_ROT_DEG + DIAL_SWEEP_DEG * rpm / RPM_GAUGE_MAX) * DEG2RAD;

    const int32_t tip_x = DIAL_R + (int32_t)lroundf(cosf(a) * NEEDLE_LEN);
    const int32_t tip_y = DIAL_R + (int32_t)lroundf(sinf(a) * NEEDLE_LEN);

    const int32_t min_x = LV_MIN(tip_x, DIAL_R);
    const int32_t min_y = LV_MIN(tip_y, DIAL_R);

    // Scaled here rather than by ui_scale.h — lv_line_set_points() keeps the
    // caller's array instead of copying it, so it can't be shimmed through a
    // temporary. See the matching note in ui_Screen6.c / ui_Screen8.c.
    needle_points[0].x = ui_s(DIAL_R) - ui_s(min_x);
    needle_points[0].y = ui_s(DIAL_R) - ui_s(min_y);
    needle_points[1].x = ui_s(tip_x)  - ui_s(min_x);
    needle_points[1].y = ui_s(tip_y)  - ui_s(min_y);

    lv_line_set_points(dial_needle, needle_points, 2);
    lv_obj_set_pos(dial_needle, min_x, min_y);
}

void ui_Screen10_set_rpm(uint16_t rpm)
{
    // Screen10 is built once at boot but only one screen is ever on the panel;
    // repainting a needle nobody can see just burns framebuffer bandwidth.
    if(dial_needle == NULL || lv_screen_active() != ui_Screen10) return;

    if(rpm > RPM_GAUGE_MAX) rpm = RPM_GAUGE_MAX;

    // Needle inertia: a first-order lag, so the needle sweeps into place rather
    // than snapping between samples. At the 30 ms call rate this is ~110 ms.
    needle_rpm += ((float)rpm - needle_rpm) * 0.25f;
    if(fabsf((float)rpm - needle_rpm) < 5.0f) needle_rpm = (float)rpm;

    // Skip the redraw entirely once the needle has settled: below a tenth of a
    // degree the line lands on the same pixels anyway.
    const int32_t a10 = (int32_t)lroundf(needle_rpm * (DIAL_SWEEP_DEG * 10.0f) / RPM_GAUGE_MAX);
    if(a10 != needle_a10) {
        needle_a10 = a10;
        needle_point_at(needle_rpm);
    }

    const int32_t zone = (rpm >= RPM_GAUGE_REDLINE) ? 2 : (rpm >= RPM_GAUGE_AMBER) ? 1 : 0;
    if(zone != needle_zone) {
        needle_zone = zone;
        lv_obj_set_style_line_color(dial_needle, zone_color(zone), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(dial_readout, zone_color(zone), LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    // Digital readout, quantised to 100 RPM so it stays legible while sweeping
    // and doesn't repaint a 5-digit DSEG label on every frame.
    const int32_t rounded = ((int32_t)rpm + 50) / 100 * 100;
    if(rounded != shown_rpm) {
        shown_rpm = rounded;
        lv_label_set_text_fmt(dial_readout, "%d", (int)rounded);
    }

    const bool lit = (rpm >= RPM_GAUGE_REDLINE);
    if(lit != shift_lit) {
        shift_lit = lit;
        lv_obj_set_style_bg_color(dial_shiftbar,
                                  lit ? lv_color_hex(0xFF1020) : lv_color_hex(0x2A1015),
                                  LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_width(dial_shiftbar, lit ? 20 : 0,
                                      LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(dial_shiftbar,
                                    lit ? lv_color_hex(0xFFFFFF) : lv_color_hex(0x6A3038),
                                    LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

void ui_Screen10_screen_init(void)
{
    ui_Screen10 = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Screen10, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Screen10, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Screen10, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Create navigation buttons
    ui_screen_nav_buttons_t nav = ui_screen_nav_buttons_create(ui_Screen10);
    ui_Screen10_dashboardbutton = nav.dashboard_btn;
    ui_Screen10_menubutton = nav.menu_btn;

    ui_rpm_carousel_attach(ui_Screen10);

    // No ui_screen_title_create() here: the dial owns the whole panel, and
    // ui_rpm_carousel_attach() has already put the view's name and the position
    // dots in the strip of black next to the nav button.



    // Dial container: zero padding, so every child's coordinates are dial-local
    // and the centre is exactly (DIAL_R, DIAL_R). Aligned by its centre rather
    // than an edge, so it is immune to any padding the theme puts on a screen.
    lv_obj_t * cont = lv_obj_create(ui_Screen10);
    lv_obj_set_size(cont, DIAL_SIZE, DIAL_SIZE);
    lv_obj_align(cont, LV_ALIGN_CENTER, 0, DIAL_Y_OFFSET);
    lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Face: a dark disc behind the ticks, so the half dial reads as an
    // instrument rather than as marks floating on black.
    lv_obj_t * face = lv_obj_create(cont);
    lv_obj_set_size(face, DIAL_SIZE, DIAL_SIZE);
    lv_obj_set_pos(face, 0, -30);
    lv_obj_remove_flag(face, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(face, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(face, lv_color_hex(0x11151C), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(face, lv_color_hex(0x04060A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(face, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(face, lv_color_hex(0x3A4150), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(face, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Redline styling for the 12k-14k section: arc, major ticks and minor ticks.
    lv_style_init(&style_redline_arc);
    lv_style_set_line_color(&style_redline_arc, lv_color_hex(0xFF2A2A));
    lv_style_set_line_width(&style_redline_arc, 6);

    lv_style_init(&style_redline_major);
    lv_style_set_line_color(&style_redline_major, lv_color_hex(0xFF2A2A));
    lv_style_set_line_width(&style_redline_major, 6);
    lv_style_set_text_color(&style_redline_major, lv_color_hex(0xFF5555));

    lv_style_init(&style_redline_minor);
    lv_style_set_line_color(&style_redline_minor, lv_color_hex(0xB01818));
    lv_style_set_line_width(&style_redline_minor, 3);

    // Dial. 29 ticks over 0..14000 puts a minor every 500 RPM; every 4th is a
    // major, i.e. one labelled tick per 2000 RPM — the same scale as Screen6
    // and Screen7, just stretched over the full width.
    lv_obj_t * scale = lv_scale_create(cont);
    lv_obj_set_size(scale, DIAL_SIZE, DIAL_SIZE);
    lv_obj_set_pos(scale, 0, -30);
    lv_scale_set_mode(scale, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(scale, 0, RPM_GAUGE_MAX);
    lv_scale_set_total_tick_count(scale, 29);
    lv_scale_set_major_tick_every(scale, 4);
    lv_scale_set_angle_range(scale, DIAL_SWEEP_DEG);
    lv_scale_set_rotation(scale, DIAL_ROT_DEG);
    lv_scale_set_label_show(scale, true);
    lv_scale_set_text_src(scale, tick_labels);

    lv_obj_set_style_bg_opa(scale, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(scale, lv_color_hex(0x4A5262), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 4, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0xE8E8F0), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 6, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 30, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(scale, lv_color_hex(0xD8DCE6), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(scale, &lv_font_montserrat_28, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_radial(scale, 14, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0x6C7486), LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 18, LV_PART_ITEMS | LV_STATE_DEFAULT);

    lv_scale_section_t * redline = lv_scale_add_section(scale);
    lv_scale_section_set_range(redline, RPM_GAUGE_REDLINE, RPM_GAUGE_MAX);
    lv_scale_section_set_style(redline, LV_PART_MAIN, &style_redline_arc);
    lv_scale_section_set_style(redline, LV_PART_INDICATOR, &style_redline_major);
    lv_scale_section_set_style(redline, LV_PART_ITEMS, &style_redline_minor);

    // Digital readout — moved down-left into the black pocket outside the
    // dial's face (the same pocket Screen8 leaves empty in its top corners),
    // now that the middle of the dial is spoken for by the gear number below.
    dial_readout = lv_label_create(ui_Screen10);
    lv_obj_set_width(dial_readout, 250);
    lv_obj_set_style_text_align(dial_readout, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dial_readout, lv_color_hex(0xE8E8F0), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(dial_readout, &ui_font_DSEG60, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(dial_readout, "00000");
    lv_obj_align(dial_readout, LV_ALIGN_BOTTOM_MID, -200, -10);

    lv_obj_t * unit = lv_label_create(ui_Screen10);
    lv_label_set_text(unit, "RPM");
    lv_obj_set_style_text_color(unit, lv_color_hex(0x7A8290), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(unit, &lv_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(unit, LV_ALIGN_BOTTOM_LEFT, 24, -8);

    // Needle, then the hub over the pivot: creation order is z-order, so the
    // needle passes over the readout and the hub covers the needle's root.
    dial_needle = lv_line_create(cont);
    lv_obj_set_style_line_width(dial_needle, NEEDLE_WIDTH, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(dial_needle, lv_color_hex(0xE8E8F0), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_rounded(dial_needle, true, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Hub, half of it below the bottom edge of the panel.
    lv_obj_t * hub = lv_obj_create(cont);
    lv_obj_set_size(hub, 120, 120);
    lv_obj_align(hub, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(hub, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(hub, lv_color_hex(0x9AA2B4), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(hub, lv_color_hex(0x30353F), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(hub, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(hub, lv_color_hex(0x1A1D24), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(hub, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    // BIG gear indicator, dead centre of the panel — created last (a sibling
    // of `cont`, not a child of it) so it paints over the whole dial subtree,
    // including the needle: at RPM values where the needle swings anywhere
    // near vertical it visibly cuts across the shaft. Same styling as the
    // dashboard's own ui_gearnum for a consistent look between screens.
    ui_Screen10_gearnum = lv_label_create(ui_Screen10);
    lv_obj_set_size(ui_Screen10_gearnum, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(ui_Screen10_gearnum, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(ui_Screen10_gearnum, "-");
    lv_obj_set_style_radius(ui_Screen10_gearnum, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(ui_Screen10_gearnum, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_Screen10_gearnum, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_Screen10_gearnum, &ui_font_EXO256, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(ui_Screen10_gearnum, lv_color_hex(0xFA0808), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(ui_Screen10_gearnum, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(ui_Screen10_gearnum, lv_color_hex(0x16E524), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(ui_Screen10_gearnum, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(ui_Screen10_gearnum, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_spread(ui_Screen10_gearnum, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_offset_x(ui_Screen10_gearnum, -2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_offset_y(ui_Screen10_gearnum, 2, LV_PART_MAIN | LV_STATE_DEFAULT);





    // Shift bar, in the black above the arc — shrunk from Screen8's 44 px tall
    // / 6 px margin (50 px needed) to fit the 40 px gap left once the dial is
    // pulled up. Dark until the redline.
    dial_shiftbar = lv_label_create(ui_Screen10);
    lv_label_set_text(dial_shiftbar, "SHIFT");
    lv_obj_set_size(dial_shiftbar, 180, 34);
    lv_obj_align(dial_shiftbar, LV_ALIGN_TOP_MID, 0, 50);
    lv_obj_set_style_text_align(dial_shiftbar, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(dial_shiftbar, &lv_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dial_shiftbar, lv_color_hex(0x6A3038), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(dial_shiftbar, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(dial_shiftbar, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(dial_shiftbar, lv_color_hex(0x2A1015), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(dial_shiftbar, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(dial_shiftbar, lv_color_hex(0x55202A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(dial_shiftbar, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(dial_shiftbar, lv_color_hex(0xFF1020), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(dial_shiftbar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);



    needle_rpm  = 0.0f;
    needle_a10  = INT32_MIN;
    needle_zone = -1;
    shown_rpm   = INT32_MIN;
    shift_lit   = false;
    needle_point_at(0.0f);
}

void ui_Screen10_screen_destroy(void)
{
    lv_obj_del(ui_Screen10);
    ui_Screen10 = NULL;
    ui_Screen10_dashboardbutton = NULL;
    ui_Screen10_menubutton = NULL;
    ui_Screen10_gearnum = NULL;
    dial_needle   = NULL;
    dial_readout  = NULL;
    dial_shiftbar = NULL;
}
