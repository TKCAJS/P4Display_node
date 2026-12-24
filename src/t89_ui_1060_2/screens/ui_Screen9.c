// Screen 9 - RPM 4: the Screen8 half-dial done as a brass-and-parchment
// instrument, with fancypointer.png as the needle.
//
// The pointer is drawn over the finished picture by needle_fb.c, which turns the
// image itself: LVGL's own image rotation took this screen down to ~12 fps.
//
// The image is pre-scaled by the converter (see images/fancypointer.c), so it is
// drawn 1:1.

#include "ui.h"

#define PANEL_H         600
#define DIAL_SIZE       1024
#define DIAL_R          (DIAL_SIZE / 2)
#define DIAL_Y_OFFSET   (PANEL_H / 2)       // dial centre on the bottom edge
#define DIAL_ROT_DEG    180                 // 0 RPM at 9 o'clock ...
#define DIAL_SWEEP_DEG  180                 // ... sweeping clockwise to 3 o'clock

// Rotation pivot for fancypointer.c, in image pixels. Y is the row the tip lies
// on, so the pointer reads true. X is 43 px OUTSIDE the left edge, which brings
// the tip out to the inner end of the ticks.
//
// The cost is that the boss orbits the dial centre rather than spinning in
// place and swings clear of the brass as it sweeps. Deliberate: covering it
// needs a far bigger hub, which reads as too heavy for this dial.
#define POINTER_PIVOT_X (-43)
#define POINTER_PIVOT_Y 33
#define HUB_SIZE        138                 // even, so it centres exactly on the pivot

// Aged ivory face, brass bezel, iron-gall lettering.
#define COL_FACE        0xE8DFC8
#define COL_FACE_AGED   0xCFC0A0
#define COL_BRASS       0x8C6A32
#define COL_INK         0x2E2519
#define COL_INK_LIGHT   0x6B5A44
#define COL_RED         0x8E2018

const needle_fb_dial_t ui_Screen9_dial = {
    .screen = &ui_Screen9,
    .mount = { .cx = DIAL_R - 0.5f, .cy = PANEL_H - 0.5f, .hub_r = HUB_SIZE / 2 },
    .image   = { &fancypointer, &fancypointer, &fancypointer },
    .pivot_x = POINTER_PIVOT_X,
    .pivot_y = POINTER_PIVOT_Y,
    .rot_deg   = DIAL_ROT_DEG,
    .sweep_deg = DIAL_SWEEP_DEG,
};

lv_obj_t * ui_Screen9;
lv_obj_t * ui_Screen9_dashboardbutton = NULL;
lv_obj_t * ui_Screen9_menubutton = NULL;

static lv_obj_t * dial_readout = NULL;

// Dial state, all reset by ui_Screen9_screen_init().
static int32_t shown_rpm  = INT32_MIN;

static lv_style_t style_redline_arc;
static lv_style_t style_redline_major;
static lv_style_t style_redline_minor;

// Thousands, one entry per major tick — 8 majors for 29 ticks at
// major_tick_every 4, the same scale as the other three rev counters.
static const char * tick_labels[] = {"0", "2", "4", "6", "8", "10", "12", "14", NULL};

void ui_Screen9_set_rpm(uint16_t rpm)
{
    // Screen9 is built once at boot but only one screen is ever on the panel;
    // repainting a readout nobody can see just burns framebuffer bandwidth.
    if(dial_readout == NULL || lv_screen_active() != ui_Screen9) return;

    if(rpm > RPM_GAUGE_MAX) rpm = RPM_GAUGE_MAX;

    // Quantised to 100 RPM so the plate is not re-lettered on every frame.
    const int32_t rounded = ((int32_t)rpm + 50) / 100 * 100;
    if(rounded != shown_rpm) {
        shown_rpm = rounded;
        lv_label_set_text_fmt(dial_readout, "%d", (int)rounded);
    }
}

void ui_Screen9_screen_init(void)
{
    ui_Screen9 = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Screen9, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Screen9, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Screen9, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Create navigation buttons
    ui_screen_nav_buttons_t nav = ui_screen_nav_buttons_create(ui_Screen9);
    ui_Screen9_dashboardbutton = nav.dashboard_btn;
    ui_Screen9_menubutton = nav.menu_btn;

    ui_rpm_carousel_attach(ui_Screen9);

    // Dial container: zero padding, so every child's coordinates are dial-local
    // and the centre is exactly (DIAL_R, DIAL_R). Aligned by its centre rather
    // than an edge, so it is immune to any padding the theme puts on a screen.
    lv_obj_t * cont = lv_obj_create(ui_Screen9);
    lv_obj_set_size(cont, DIAL_SIZE, DIAL_SIZE);
    lv_obj_align(cont, LV_ALIGN_CENTER, 0, DIAL_Y_OFFSET);
    lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Face: ivory, darkening towards the bottom like aged paper, in a brass
    // bezel.
    lv_obj_t * face = lv_obj_create(cont);
    lv_obj_set_size(face, DIAL_SIZE, DIAL_SIZE);
    lv_obj_set_pos(face, 0, 0);
    lv_obj_remove_flag(face, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(face, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(face, lv_color_hex(COL_FACE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(face, lv_color_hex(COL_FACE_AGED), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(face, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(face, lv_color_hex(COL_BRASS), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(face, 7, LV_PART_MAIN | LV_STATE_DEFAULT);

    // The hairline ring inside the ticks that every dial of this era has. Even
    // diameter only, so it stays exactly concentric in the 800 px container.
    lv_obj_t * ring = lv_obj_create(cont);
    lv_obj_set_size(ring, 895, 895);
    lv_obj_align(ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ring, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ring, lv_color_hex(COL_INK_LIGHT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ring, 2, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Redline sector, painted on rather than lit up: deep red, no glow.
    lv_style_init(&style_redline_arc);
    lv_style_set_line_color(&style_redline_arc, lv_color_hex(COL_RED));
    lv_style_set_line_width(&style_redline_arc, 8);

    lv_style_init(&style_redline_major);
    lv_style_set_line_color(&style_redline_major, lv_color_hex(COL_RED));
    lv_style_set_line_width(&style_redline_major, 6);
    lv_style_set_text_color(&style_redline_major, lv_color_hex(COL_RED));

    lv_style_init(&style_redline_minor);
    lv_style_set_line_color(&style_redline_minor, lv_color_hex(COL_RED));
    lv_style_set_line_width(&style_redline_minor, 3);

    // Dial. 29 ticks over 0..14000 puts a minor every 500 RPM; every 4th is a
    // major, i.e. one labelled tick per 2000 RPM.
    lv_obj_t * scale = lv_scale_create(cont);
    lv_obj_set_size(scale, DIAL_SIZE, DIAL_SIZE);
    lv_obj_set_pos(scale, 0, 0);
    lv_scale_set_mode(scale, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(scale, 0, RPM_GAUGE_MAX);
    lv_scale_set_total_tick_count(scale, 29);
    lv_scale_set_major_tick_every(scale, 4);
    lv_scale_set_angle_range(scale, DIAL_SWEEP_DEG);
    lv_scale_set_rotation(scale, DIAL_ROT_DEG);
    lv_scale_set_label_show(scale, true);
    lv_scale_set_text_src(scale, tick_labels);

    lv_obj_set_style_bg_opa(scale, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(scale, lv_color_hex(COL_INK), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(COL_INK), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 7, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 37, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(scale, lv_color_hex(COL_INK), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(scale, &lv_font_montserrat_36, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_radial(scale, 17, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(COL_INK_LIGHT), LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 20, LV_PART_ITEMS | LV_STATE_DEFAULT);

    lv_scale_section_t * redline = lv_scale_add_section(scale);
    lv_scale_section_set_range(redline, RPM_GAUGE_REDLINE, RPM_GAUGE_MAX);
    lv_scale_section_set_style(redline, LV_PART_MAIN, &style_redline_arc);
    lv_scale_section_set_style(redline, LV_PART_INDICATOR, &style_redline_major);
    lv_scale_section_set_style(redline, LV_PART_ITEMS, &style_redline_minor);

    // Maker's signature, in the hand-lettered style these dials were finished
    // with. The pointer sweeps over it, as it would on the real thing.
    lv_obj_t * maker = lv_label_create(cont);
    lv_label_set_text(maker, "T89 Motor Co.");
    lv_obj_set_style_text_color(maker, lv_color_hex(COL_INK_LIGHT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(maker, &ui_font_inkfree40, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(maker, LV_ALIGN_CENTER, 0, -287);

    // Fixed width and centred text, so the invalidated area is the same every
    // update instead of growing and shrinking with the digits.
    dial_readout = lv_label_create(cont);
    lv_obj_set_width(dial_readout, 400);
    lv_obj_set_style_text_align(dial_readout, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dial_readout, lv_color_hex(COL_INK), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(dial_readout, &lv_font_montserrat_48, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(dial_readout, "0");
    lv_obj_align(dial_readout, LV_ALIGN_CENTER, 0, -187);

    lv_obj_t * unit = lv_label_create(cont);
    lv_label_set_text(unit, "R.P.M.");
    lv_obj_set_style_text_color(unit, lv_color_hex(COL_INK_LIGHT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(unit, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(unit, LV_ALIGN_CENTER, 0, -125);

    lv_obj_t * hub = lv_obj_create(cont);
    lv_obj_set_size(hub, HUB_SIZE, HUB_SIZE);
    lv_obj_align(hub, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(hub, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(hub, lv_color_hex(0xC9A227), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_color(hub, lv_color_hex(0x6E5219), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(hub, LV_GRAD_DIR_VER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(hub, lv_color_hex(0x3A2E14), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(hub, 3, LV_PART_MAIN | LV_STATE_DEFAULT);

    shown_rpm  = INT32_MIN;
}

void ui_Screen9_screen_destroy(void)
{
    lv_obj_del(ui_Screen9);
    ui_Screen9 = NULL;
    ui_Screen9_dashboardbutton = NULL;
    ui_Screen9_menubutton = NULL;
    dial_readout = NULL;
}
