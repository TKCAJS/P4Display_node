// Screen 3 - Two Button Screen

#include "ui.h"
#include "ui_scale.h"   /* 1.25x layout scale for the 1024x600 panel */

lv_obj_t * ui_Screen3;
lv_obj_t * ui_Screen3_dashboardbutton = NULL;
lv_obj_t * ui_Screen3_menubutton = NULL;
lv_obj_t * ui_Screen3_clutch_img = NULL;

// Clutch plate rotation: 6 rpm, i.e. one turn every 10 s.
//
// lv_image_set_rotation() works in 0.1 degree units, so a full turn is 3600 of
// them. Running 0 -> 3600 over 10 s on a linear path is a constant 36 deg/s,
// and the wrap is seamless because set_rotation() normalises 3600 back to 0.
//
// The pivot is left at its default, the image centre (LV_PCT(50) on both axes),
// which is correct whatever the source size. This board's clutch.c is pre-cut
// at 375x375 so the rotation is the only transform applied.
#define CLUTCH_TURN_MS 10000

static void clutch_rotation_anim_cb(void * var, int32_t v)
{
    lv_image_set_rotation((lv_obj_t *)var, v);
}

void ui_Screen3_screen_init(void)
{
    ui_Screen3 = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Screen3, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Screen3, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Screen3, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Create navigation buttons
    ui_screen_nav_buttons_t nav = ui_screen_nav_buttons_create(ui_Screen3);
    ui_Screen3_dashboardbutton = nav.dashboard_btn;
    ui_Screen3_menubutton = nav.menu_btn;

    // Title
    ui_screen_title_create(ui_Screen3, "CLUTCH");

    // Clutch plate image, turning continuously at 6 rpm
    ui_Screen3_clutch_img = lv_image_create(ui_Screen3);
    lv_image_set_src(ui_Screen3_clutch_img, &clutch);
    lv_obj_center(ui_Screen3_clutch_img);

    // Nearest-neighbour sampling for the rotation. LVGL's antialiased transform
    // reads 4 source texels per output pixel; this reads 1. The rotated image is
    // what limits this screen's frame rate, and the frame rate IS the animation's
    // smoothness here, so the trade buys motion at the cost of harder edges.
    // Measured on the 7" board at a 375px plate: 115 ms/frame (8.8 fps)
    // antialiased vs 85 ms (11.8 fps) without.
    lv_image_set_antialias(ui_Screen3_clutch_img, false);

    // Runs for the life of the node: screens are built once in ui_init() and
    // never destroyed. That costs nothing while Screen3 is hidden — LVGL skips
    // invalidation for objects that are not on the active screen, so the only
    // work is the callback itself.
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ui_Screen3_clutch_img);
    lv_anim_set_exec_cb(&a, clutch_rotation_anim_cb);
    lv_anim_set_values(&a, 0, 3600);
    lv_anim_set_duration(&a, CLUTCH_TURN_MS);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);   // constant angular speed
    lv_anim_start(&a);

}

void ui_Screen3_screen_destroy(void)
{
    // Stop the rotation animation before destroying the screen
    if (ui_Screen3_clutch_img != NULL) {
        lv_anim_delete(ui_Screen3_clutch_img, NULL);
    }

    lv_obj_del(ui_Screen3);
    ui_Screen3 = NULL;
    ui_Screen3_dashboardbutton = NULL;
    ui_Screen3_menubutton = NULL;
    ui_Screen3_clutch_img = NULL;
}
