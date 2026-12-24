// Screen 6 - Test: rev counter drawn with stock LVGL widgets
//
// lv_scale supplies the dial (arc, ticks, labels, redline section); the needle
// is drawn over the finished picture by needle_fb.c, in step with the panel.
// Nothing here needs vector graphics, so LV_MEM_SIZE stays at its stock 64 KB.

#include "ui.h"

#define GAUGE_SIZE      588                 // 600 panel - 6 px top and bottom
#define GAUGE_R         (GAUGE_SIZE / 2)
// Rotated so the 12 sits at 12 o'clock: 270 deg (straight up) minus the
// 231.4 deg the sweep has covered by 12000 RPM leaves 38.6, rounded to 39 —
// within half a degree, about 1.5 px out at this radius. Same 270 deg sweep and
// tick spacing as before, so the uncovered quadrant now faces right.
#define GAUGE_ROT_DEG   39
#define GAUGE_SWEEP_DEG 270

// Scale thresholds live in ui.h so the bar tacho on Screen7 reads the same.
#define RPM_MAX         RPM_GAUGE_MAX
#define RPM_AMBER       RPM_GAUGE_AMBER
#define RPM_REDLINE     RPM_GAUGE_REDLINE

#define NEEDLE_LEN      180                 // pivot -> tip, stops just inside the ticks
#define NEEDLE_TAIL     42                  // counterweight behind the pivot
#define NEEDLE_WIDTH    7

#define HUB_SIZE        66                  // even, so it centres exactly on the pivot

// Drawn by needle_fb.c. The dial is centred on the 1024x600 panel.
const needle_fb_dial_t ui_Screen6_dial = {
    .screen = &ui_Screen6,
    .mount = { .cx = 511.5f, .cy = 299.5f, .hub_r = HUB_SIZE / 2 },
    .line = { .r0 = -NEEDLE_TAIL, .r1 = NEEDLE_LEN, .half_width = NEEDLE_WIDTH / 2.0f },
    .rot_deg   = GAUGE_ROT_DEG,
    .sweep_deg = GAUGE_SWEEP_DEG,
};

lv_obj_t * ui_Screen6;
lv_obj_t * ui_Screen6_dashboardbutton = NULL;
lv_obj_t * ui_Screen6_menubutton = NULL;

static lv_obj_t * gauge_readout  = NULL;
static lv_obj_t * gauge_shiftled = NULL;

// Dial state, all reset by ui_Screen6_screen_init().
static int32_t shown_rpm   = INT32_MIN;
static bool    shift_lit   = false;

static lv_style_t style_redline_arc;
static lv_style_t style_redline_major;
static lv_style_t style_redline_minor;

// Thousands, so the dial reads like a tach rather than a counter. One entry per
// major tick — 8 majors for 29 ticks at major_tick_every 4.
static const char * tick_labels[] = {"0", "2", "4", "6", "8", "10", "12", "14", NULL};

void ui_Screen6_set_rpm(uint16_t rpm)
{
    // Screen6 is built once at boot but only one screen is ever on the panel;
    // repainting a readout nobody can see just burns framebuffer bandwidth.
    if(gauge_readout == NULL || lv_screen_active() != ui_Screen6) return;

    if(rpm > RPM_MAX) rpm = RPM_MAX;

    // Digital readout, quantised to 100 RPM so it stays legible while sweeping
    // and doesn't repaint a 5-digit DSEG label on every frame.
    const int32_t rounded = ((int32_t)rpm + 50) / 100 * 100;
    if(rounded != shown_rpm) {
        shown_rpm = rounded;
        lv_label_set_text_fmt(gauge_readout, "%d", (int)rounded);
    }

    const bool lit = (rpm >= RPM_REDLINE);
    if(lit != shift_lit) {
        shift_lit = lit;
        lv_obj_set_style_bg_color(gauge_shiftled,
                                  lit ? lv_color_hex(0xFF1020) : lv_color_hex(0x2A1015),
                                  LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_width(gauge_shiftled, lit ? 22 : 0,
                                      LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

void ui_Screen6_screen_init(void)
{
    ui_Screen6 = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Screen6, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Screen6, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Screen6, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Create navigation buttons
    ui_screen_nav_buttons_t nav = ui_screen_nav_buttons_create(ui_Screen6);
    ui_Screen6_dashboardbutton = nav.dashboard_btn;
    ui_Screen6_menubutton = nav.menu_btn;

    ui_rpm_carousel_attach(ui_Screen6);

    // Gauge container: zero padding, so every child's coordinates are dial-local
    // and the centre is exactly (GAUGE_R, GAUGE_R). Centred on the 480 px height,
    // which leaves the 5 px top and bottom gap a bezel can later sit in.
    lv_obj_t * cont = lv_obj_create(ui_Screen6);
    lv_obj_set_size(cont, GAUGE_SIZE, GAUGE_SIZE);
    lv_obj_align(cont, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Bezel: a dark dished disc behind the ticks so the dial reads as an
    // instrument rather than as floating marks.
    lv_obj_t * bezel = lv_obj_create(cont);
    lv_obj_set_size(bezel, GAUGE_SIZE, GAUGE_SIZE);
    lv_obj_set_pos(bezel, 0, 0);
    lv_obj_remove_flag(bezel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(bezel, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(bezel, lv_color_hex(0x161A22), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(bezel, lv_color_hex(0x05070A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(bezel, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(bezel, lv_color_hex(0x3A4150), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(bezel, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Redline styling for the 12k-14k section: arc, major ticks and minor ticks.
    lv_style_init(&style_redline_arc);
    lv_style_set_line_color(&style_redline_arc, lv_color_hex(0xFF2A2A));
    lv_style_set_line_width(&style_redline_arc, 6);

    lv_style_init(&style_redline_major);
    lv_style_set_line_color(&style_redline_major, lv_color_hex(0xFF2A2A));
    lv_style_set_line_width(&style_redline_major, 5);
    lv_style_set_text_color(&style_redline_major, lv_color_hex(0xFF5555));

    lv_style_init(&style_redline_minor);
    lv_style_set_line_color(&style_redline_minor, lv_color_hex(0xB01818));
    lv_style_set_line_width(&style_redline_minor, 3);

    // Dial. 29 ticks over 0..14000 puts a minor every 500 RPM; every 4th is a
    // major, i.e. one labelled tick per 2000 RPM.
    lv_obj_t * scale = lv_scale_create(cont);
    lv_obj_set_size(scale, GAUGE_SIZE, GAUGE_SIZE);
    lv_obj_set_pos(scale, 0, 0);
    lv_scale_set_mode(scale, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(scale, 0, RPM_MAX);
    lv_scale_set_total_tick_count(scale, 29);
    lv_scale_set_major_tick_every(scale, 4);
    lv_scale_set_angle_range(scale, GAUGE_SWEEP_DEG);
    lv_scale_set_rotation(scale, GAUGE_ROT_DEG);
    lv_scale_set_label_show(scale, true);
    lv_scale_set_text_src(scale, tick_labels);

    lv_obj_set_style_bg_opa(scale, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(scale, lv_color_hex(0x4A5262), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 5, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0xE8E8F0), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 6, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 32, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(scale, lv_color_hex(0xD8DCE6), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(scale, &lv_font_montserrat_36, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    // Labels sit LV_SCALE_DEFAULT_LABEL_GAP (15 px) in from the tick ends, which
    // the 28 px font closes up; pad_radial adds to that gap.
    lv_obj_set_style_pad_radial(scale, 20, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0x6C7486), LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 17, LV_PART_ITEMS | LV_STATE_DEFAULT);

    lv_scale_section_t * redline = lv_scale_add_section(scale);
    lv_scale_section_set_range(redline, RPM_REDLINE, RPM_MAX);
    lv_scale_section_set_style(redline, LV_PART_MAIN, &style_redline_arc);
    lv_scale_section_set_style(redline, LV_PART_INDICATOR, &style_redline_major);
    lv_scale_section_set_style(redline, LV_PART_ITEMS, &style_redline_minor);

    // Shift light, above the pivot. Dark until the redline.
    gauge_shiftled = lv_obj_create(cont);
    lv_obj_set_size(gauge_shiftled, 32, 32);
    lv_obj_align(gauge_shiftled, LV_ALIGN_CENTER, 0, -120);
    lv_obj_remove_flag(gauge_shiftled, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(gauge_shiftled, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(gauge_shiftled, lv_color_hex(0x2A1015), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(gauge_shiftled, lv_color_hex(0x55202A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(gauge_shiftled, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(gauge_shiftled, lv_color_hex(0xFF1020), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(gauge_shiftled, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Digital readout. Fixed width and centred text, so the invalidated area is
    // the same every update instead of growing and shrinking with the digits.
    gauge_readout = lv_label_create(cont);
    lv_obj_set_width(gauge_readout, 300);
    lv_obj_set_style_text_align(gauge_readout, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(gauge_readout, lv_color_hex(0x30E0FF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(gauge_readout, &ui_font_DSEG48, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(gauge_readout, "0");
    lv_obj_align(gauge_readout, LV_ALIGN_CENTER, 0, 106);

    lv_obj_t * unit = lv_label_create(cont);
    lv_label_set_text(unit, "RPM  x1000");
    lv_obj_set_style_text_color(unit, lv_color_hex(0x7A8290), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(unit, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(unit, LV_ALIGN_CENTER, 0, 175);

    lv_obj_t * hub = lv_obj_create(cont);
    lv_obj_set_size(hub, HUB_SIZE, HUB_SIZE);
    lv_obj_align(hub, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(hub, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(hub, lv_color_hex(0x9AA2B4), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(hub, lv_color_hex(0x30353F), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(hub, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(hub, lv_color_hex(0x1A1D24), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(hub, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    shown_rpm = INT32_MIN;
    shift_lit = false;
}

void ui_Screen6_screen_destroy(void)
{
    lv_obj_del(ui_Screen6);
    ui_Screen6 = NULL;
    ui_Screen6_dashboardbutton = NULL;
    ui_Screen6_menubutton = NULL;
    gauge_readout  = NULL;
    gauge_shiftled = NULL;
}
