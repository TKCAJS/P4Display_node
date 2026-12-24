// Screen 10 - RPM 5: the Screen8 half-dial, pulled up so the top of the arc
// sits at the top of the panel instead of leaving an 80 px gap there.
//
// Same orientation as Screen8 in every other respect — pivot on the bottom
// edge, needle rising up through the dial, 0 RPM on the left sweeping
// clockwise to the redline on the right. Pulling the dial up shrinks that top
// gap (just enough left for a slimmed-down shift bar) and, more usefully,
// brings screen centre closer to the open "throat" between the pivot and the
// ticks that Screen8 uses for its digital readout. That's where the big
// gear-position digit goes instead, kept on top of the needle: at RPM values
// where the needle swings anywhere near vertical it passes behind the digit. The numeric RPM readout that used to live
// there moves down-left into the black pocket outside the dial's face.
//
// Same technique as Screen8: lv_scale for the dial, needle_fb.c for the
// needle, no draw layers.

#include "ui.h"

#define PANEL_H         637
#define DIAL_SIZE       1024                // = panel width; radius is the half
#define DIAL_R          (DIAL_SIZE / 2)
// Screen8 uses +PANEL_H/2 (pivot on the bottom edge, 80 px gap above the
// dome). Pulling the pivot up by 40 px halves that gap to 40 px — just enough
// for a slimmed shift bar — and brings the open middle of the dial (where the
// gear digit goes) close to true screen centre.
#define DIAL_Y_OFFSET   (PANEL_H / 2 - 50)
#define DIAL_ROT_DEG    180                 // 0 RPM at 9 o'clock ...
#define DIAL_SWEEP_DEG  180                 // ... sweeping clockwise to 3 o'clock

#define NEEDLE_LEN      310                 // pivot -> tip, stops inside the labels
#define NEEDLE_WIDTH    10

#define HUB_SIZE        150

// Drawn by needle_fb.c, under the gear digit and the RPM readout.
const needle_fb_dial_t ui_Screen10_dial = {
    .screen = &ui_Screen10,
    .mount = {
        .cx = DIAL_R - 0.5f, .cy = 300 + DIAL_Y_OFFSET - 0.5f, .hub_r = HUB_SIZE / 2,
        .keys = {
            { 400, 180, 624, 420 },     // gear digit
            { 100, 505, 424, 599 },     // readout
        },
    },
    .line = { .r0 = 0, .r1 = NEEDLE_LEN, .half_width = NEEDLE_WIDTH / 2.0f },
    .rot_deg   = DIAL_ROT_DEG,
    .sweep_deg = DIAL_SWEEP_DEG,
};

lv_obj_t * ui_Screen10;
lv_obj_t * ui_Screen10_dashboardbutton = NULL;
lv_obj_t * ui_Screen10_menubutton = NULL;
lv_obj_t * ui_Screen10_gearnum = NULL;

static lv_obj_t * dial_readout  = NULL;
static lv_obj_t * dial_shiftbar = NULL;

// Dial state, all reset by ui_Screen10_screen_init().
static int32_t rpm_zone     = -1;           // 0 = silver, 1 = amber, 2 = red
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

void ui_Screen10_set_rpm(uint16_t rpm)
{
    // Screen10 is built once at boot but only one screen is ever on the panel;
    // repainting a readout nobody can see just burns framebuffer bandwidth.
    if(dial_readout == NULL || lv_screen_active() != ui_Screen10) return;

    if(rpm > RPM_GAUGE_MAX) rpm = RPM_GAUGE_MAX;

    const int32_t zone = (rpm >= RPM_GAUGE_REDLINE) ? 2 : (rpm >= RPM_GAUGE_AMBER) ? 1 : 0;
    if(zone != rpm_zone) {
        rpm_zone = zone;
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
        lv_obj_set_style_shadow_width(dial_shiftbar, lit ? 25 : 0,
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
    lv_obj_set_pos(face, 0, -37);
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
    lv_obj_set_pos(scale, 0, -37);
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
    lv_obj_set_style_line_width(scale, 5, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0xE8E8F0), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 7, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 37, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(scale, lv_color_hex(0xD8DCE6), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(scale, &lv_font_montserrat_36, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_radial(scale, 17, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    lv_obj_set_style_line_color(scale, lv_color_hex(0x6C7486), LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(scale, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_length(scale, 22, LV_PART_ITEMS | LV_STATE_DEFAULT);

    lv_scale_section_t * redline = lv_scale_add_section(scale);
    lv_scale_section_set_range(redline, RPM_GAUGE_REDLINE, RPM_GAUGE_MAX);
    lv_scale_section_set_style(redline, LV_PART_MAIN, &style_redline_arc);
    lv_scale_section_set_style(redline, LV_PART_INDICATOR, &style_redline_major);
    lv_scale_section_set_style(redline, LV_PART_ITEMS, &style_redline_minor);

    // Digital readout — moved down-left into the black pocket outside the
    // dial's face (the same pocket Screen8 leaves empty in its top corners),
    // now that the middle of the dial is spoken for by the gear number below.
    dial_readout = lv_label_create(ui_Screen10);
    lv_obj_set_width(dial_readout, 312);
    lv_obj_set_style_text_align(dial_readout, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dial_readout, lv_color_hex(0xE8E8F0), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(dial_readout, &ui_font_DSEG60, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(dial_readout, "00000");
    lv_obj_align(dial_readout, LV_ALIGN_BOTTOM_MID, -250, -12);

    lv_obj_t * unit = lv_label_create(ui_Screen10);
    lv_label_set_text(unit, "RPM");
    lv_obj_set_style_text_color(unit, lv_color_hex(0x7A8290), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(unit, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(unit, LV_ALIGN_BOTTOM_LEFT, 30, -10);

    // Hub, half of it below the bottom edge of the panel.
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

    // BIG gear indicator, dead centre of the panel. The needle passes behind it:
    // ui_Screen10_dial keys on its white, so it must stay white. Same styling as
    // the dashboard's own ui_gearnum for a consistent look between screens.
    ui_Screen10_gearnum = lv_label_create(ui_Screen10);
    lv_obj_set_size(ui_Screen10_gearnum, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(ui_Screen10_gearnum, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(ui_Screen10_gearnum, "-");
    lv_obj_set_style_radius(ui_Screen10_gearnum, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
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
    lv_obj_set_size(dial_shiftbar, 225, 42);
    lv_obj_align(dial_shiftbar, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_set_style_text_align(dial_shiftbar, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(dial_shiftbar, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dial_shiftbar, lv_color_hex(0x6A3038), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(dial_shiftbar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(dial_shiftbar, 7, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(dial_shiftbar, lv_color_hex(0x2A1015), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(dial_shiftbar, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(dial_shiftbar, lv_color_hex(0x55202A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(dial_shiftbar, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(dial_shiftbar, lv_color_hex(0xFF1020), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(dial_shiftbar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);



    rpm_zone  = -1;
    shown_rpm = INT32_MIN;
    shift_lit = false;
}

void ui_Screen10_screen_destroy(void)
{
    lv_obj_del(ui_Screen10);
    ui_Screen10 = NULL;
    ui_Screen10_dashboardbutton = NULL;
    ui_Screen10_menubutton = NULL;
    ui_Screen10_gearnum = NULL;
    dial_readout  = NULL;
    dial_shiftbar = NULL;
}
