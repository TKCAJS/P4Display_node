// Screen 6 - rev counter
//
// The dial is one picture, images/dial_face.c, drawn by tools/make_dial.py:
// bezel, ticks, numerals, windows and hub. LVGL adds what changes - digital readout,
// gear, shift bars - and needle_fb.c draws the needle over the finished
// picture in step with the panel.
//
// The 12 sits at 12 o'clock, so the needle stands upright at the shift point
// and can be read without looking at the numbers.

#include "ui.h"

// The dial is centred on the 1024x600 panel; offsets below are from its pivot.
// Angles, hub and windows must match tools/make_dial.py.
#define DIAL_ROT_DEG    39                  // 0 RPM, clockwise from 3 o'clock
#define DIAL_SWEEP_DEG  270
#define HUB_R           36
#define READOUT_Y       109
#define GEAR_X          170                 // in the quarter the sweep leaves empty
#define GEAR_Y          -28

#define SHIFT_BAR_X     362                 // centre of each bar, either side of the dial
#define SHIFT_BAR_Y     30                  // down a little, clear of the nav buttons
#define SHIFT_BAR_W     44
#define SHIFT_BAR_H     420
#define SHIFT_SEGS      6                   // per bar, lit from the bottom up
#define SHIFT_SEG_PITCH (SHIFT_BAR_H / SHIFT_SEGS)
#define SHIFT_SEG_GAP   6

const needle_fb_dial_t ui_Screen6_dial = {
    .screen = &ui_Screen6,
    .mount = {
        .cx = 511.5f, .cy = 299.5f, .hub_r = HUB_R,
    },
    .image   = &needle_dagger,
    .pivot_x = 66,              // as printed by tools/make_needles.py
    .pivot_y = 21,
    .rot_deg   = DIAL_ROT_DEG,
    .sweep_deg = DIAL_SWEEP_DEG,
};

lv_obj_t * ui_Screen6;
lv_obj_t * ui_Screen6_dashboardbutton = NULL;
lv_obj_t * ui_Screen6_menubutton = NULL;
lv_obj_t * ui_Screen6_gearnum = NULL;

static lv_obj_t * readout      = NULL;
static lv_obj_t * shift_seg[2][SHIFT_SEGS];     // [side][0 = bottom]

// What is on screen, all reset by ui_Screen6_screen_init().
static int32_t shown_rpm  = INT32_MIN;
static int32_t shown_zone = -1;             // 0 = normal, 1 = amber, 2 = redline
static int32_t seg_zone[SHIFT_SEGS];

static const uint32_t lamp_color[] = { 0x0D1015, 0xFFB020, 0xFF1A1A };

void ui_Screen6_set_rpm(uint16_t rpm)
{
    // Screen6 is built once at boot but only one screen is ever on the panel;
    // repainting a readout nobody can see just burns memory bandwidth.
    if(readout == NULL || lv_screen_active() != ui_Screen6) return;

    if(rpm > RPM_GAUGE_MAX) rpm = RPM_GAUGE_MAX;

    // Quantised to 100 RPM so it stays legible while sweeping and doesn't
    // repaint a 5-digit label on every frame.
    const int32_t rounded = ((int32_t)rpm + 50) / 100 * 100;
    if(rounded != shown_rpm) {
        shown_rpm = rounded;
        lv_label_set_text_fmt(readout, "%d", (int)rounded);
    }

    const int32_t zone = (rpm >= RPM_GAUGE_REDLINE) ? 2 : (rpm >= RPM_GAUGE_AMBER) ? 1 : 0;
    if(zone != shown_zone) {
        shown_zone = zone;
        static const uint32_t text[] = { 0xE8EBF2, 0xFFB020, 0xFF2A2A };
        lv_obj_set_style_text_color(readout, lv_color_hex(text[zone]), LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    // One pair of segments per call. Repainting both bars at once is more than
    // the needle's frame has room for, and it visibly skips.
    for(int i = 0; i < SHIFT_SEGS; i++) {
        if(seg_zone[i] == zone) continue;
        seg_zone[i] = zone;
        for(int side = 0; side < 2; side++) {
            lv_obj_set_style_bg_color(shift_seg[side][i], lv_color_hex(lamp_color[zone]), LV_PART_MAIN | LV_STATE_DEFAULT);
        }
        break;
    }
}

static lv_obj_t * readout_label_create(const char * text, uint32_t color)
{
    lv_obj_t * label = lv_label_create(ui_Screen6);
    lv_obj_set_width(label, 250);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(label, &ui_font_DSEG48, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, READOUT_Y);
    return label;
}

void ui_Screen6_screen_init(void)
{
    ui_Screen6 = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Screen6, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Screen6, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Screen6, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Shift bars: dark until amber, red from the redline. Big and at the edges,
    // so they register without looking away from the track.
    for(int side = 0; side < 2; side++) {
        for(int i = 0; i < SHIFT_SEGS; i++) {
            lv_obj_t * seg = lv_obj_create(ui_Screen6);
            shift_seg[side][i] = seg;
            lv_obj_set_size(seg, SHIFT_BAR_W, SHIFT_SEG_PITCH - SHIFT_SEG_GAP);
            lv_obj_align(seg, LV_ALIGN_CENTER, side ? SHIFT_BAR_X : -SHIFT_BAR_X,
                         SHIFT_BAR_Y + (SHIFT_BAR_H - SHIFT_SEG_PITCH) / 2 - i * SHIFT_SEG_PITCH);
            lv_obj_remove_flag(seg, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_radius(seg, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(seg, lv_color_hex(lamp_color[0]), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_color(seg, lv_color_hex(0x2A303B), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_width(seg, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
            seg_zone[i] = 0;
        }
    }

    lv_obj_t * face = lv_image_create(ui_Screen6);
    lv_image_set_src(face, &dial_face);
    lv_obj_center(face);

    // Unlit segments, then the digits in the same box: same font, width and
    // right alignment, so each digit lands exactly on its blank.
    readout_label_create("88888", 0x202020);
    readout = readout_label_create("0", 0xE8EBF2);

    // Fixed size, trimmed below the baseline: the box is what gets repainted.
    ui_Screen6_gearnum = lv_label_create(ui_Screen6);
    lv_obj_set_size(ui_Screen6_gearnum, 120, 132);
    lv_obj_set_style_text_align(ui_Screen6_gearnum, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(ui_Screen6_gearnum, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_Screen6_gearnum, &ui_font_EXO2_128, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(ui_Screen6_gearnum, "-");
    lv_obj_align(ui_Screen6_gearnum, LV_ALIGN_CENTER, GEAR_X, GEAR_Y);

    // Last, so nothing covers their touch area.
    ui_screen_nav_buttons_t nav = ui_screen_nav_buttons_create(ui_Screen6);
    ui_Screen6_dashboardbutton = nav.dashboard_btn;
    ui_Screen6_menubutton = nav.menu_btn;

    shown_rpm  = INT32_MIN;
    shown_zone = -1;
}

void ui_Screen6_screen_destroy(void)
{
    lv_obj_del(ui_Screen6);
    ui_Screen6 = NULL;
    ui_Screen6_dashboardbutton = NULL;
    ui_Screen6_menubutton = NULL;
    ui_Screen6_gearnum = NULL;
    readout = NULL;
    lv_memzero(shift_seg, sizeof(shift_seg));
}
