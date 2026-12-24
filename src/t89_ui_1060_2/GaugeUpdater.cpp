#include "GaugeUpdater.h"
#include <climits>
#include <cmath>
#include "lvgl_glue.h"
#include "needle_fb.h"
#include "ui_needle.h"
#include "screens/ui_Screen4.h"
#include "screens/ui_Screen5.h"

// Screen4 target slider (C code) -> pump target temp; DisplayCan re-sends it
// to the sensor node every second from the protocol task.
extern "C" void ui_pump_target_changed(int32_t targetC) {
    canSetPumpTarget((uint8_t)targetC);
}

// Engine-temp zone colours, positioned relative to the pump target: below it
// the engine is still coming up to temperature, a little over is the pump
// doing its job, well over is trouble.
static const uint32_t ENGINE_ZONE_COLORS[4] = { 0x0A92D4, 0x33CC55, 0xFFB020, 0xFF2A2A };

static unsigned long last_temp_update = 0;
static unsigned long last_rpm_update = 0;
static unsigned long last_gear_update = 0;
static uint8_t last_gear = GEAR_UNKNOWN;

// Helper function for threshold-based LED pairs
static void updateLEDPair(uint16_t rpmValue, uint16_t threshold, lv_obj_t* led_left, lv_obj_t* led_right, bool* is_active) {
    if (rpmValue >= threshold && !*is_active) {
        lv_led_on(led_left);
        lv_led_on(led_right);
        *is_active = true;
    } else if (rpmValue < threshold && *is_active) {
        lv_led_off(led_left);
        lv_led_off(led_right);
        *is_active = false;
    }
}

// Cooling-page repaint gate. `*shown` holds the whole °C / % currently on
// screen; it only moves once the reading is a full unit away from it, so the
// arcs and DSEG48 labels step one at a time while a value parked on a rounding
// boundary (74.5) still can't flip 74/75 every tick. That matters because
// repainting a full anti-aliased arc + big label is a PSRAM framebuffer burst
// that visibly jitters the panel.
static bool step_unit(float value, int* shown) {
    if (*shown != INT_MIN && fabsf(value - (float)*shown) < 1.0f) return false;
    *shown = (int)lroundf(value);
    return true;
}

// LED flash state (12k RPM) - independent timer
static unsigned long last_led_flash_update = 0;
static bool led_12k_active = false;
static bool led_12k_flash_state = false;

static void updateLEDFlash(uint16_t rpmValue) {
    const uint32_t LED_FLASH_MS = 100;
    unsigned long now = millis();

    if (now - last_led_flash_update >= LED_FLASH_MS) {
        if (rpmValue >= 11500) {
            if (!led_12k_active) {
                led_12k_active = true;
            }
            led_12k_flash_state = !led_12k_flash_state;
            if (led_12k_flash_state) {
                lv_led_on(ui_Button1);
            } else {
                lv_led_off(ui_Button1);
            }
        } else {
            if (led_12k_active) {
                lv_led_off(ui_Button1);
                led_12k_active = false;
                led_12k_flash_state = false;
            }
        }
        last_led_flash_update = now;
    }
}

// 1..10, or 0 for none of them.
static int screenNumber(const lv_obj_t* scr) {
    lv_obj_t* const screens[] = { ui_Screen1, ui_Screen2, ui_Screen3, ui_Screen4, ui_Screen5,
                                  ui_Screen6, ui_Screen7, ui_Screen8, ui_Screen9, ui_Screen10 };
    for (int i = 0; i < 10; i++) if (screens[i] == scr) return i + 1;
    return 0;
}

// Frame timing, every 2 s and at each screen change so a line covers one screen
// only. [LVGL] work = render + flush. [NEEDLE] is the direct needle: work is
// all it does per frame, late = frames that missed a panel refresh (~16 ms).
static void logFrameTiming(unsigned long now) {
    static unsigned long last = 0;
    static const lv_obj_t* shown = nullptr;
    const lv_obj_t* scr = lv_screen_active();
    if (scr == shown && now - last < 2000) return;

    lvgl_frame_stats_t fs;
    lvgl_glue_take_frame_stats(&fs);
    needle_fb_stats_t ns;
    needle_fb_take_stats(&ns);
    const int n = screenNumber(shown);
    const unsigned ms = (unsigned)(now - last);
    Serial.printf("[LVGL] scr=%d ms=%u n=%u slow=%u workAvg=%u workMax=%u flushAvg=%u maxGap=%u\n",
                  n, ms, (unsigned)fs.frames, (unsigned)fs.slow, (unsigned)fs.work_avg_us,
                  (unsigned)fs.work_max_us, (unsigned)fs.flush_avg_us, (unsigned)fs.gap_max_us);
    if (ns.frames) {
        Serial.printf("[NEEDLE] scr=%d ms=%u n=%u late=%u workAvg=%u workMax=%u maxGap=%u\n",
                      n, ms, (unsigned)ns.frames, (unsigned)ns.late, (unsigned)ns.work_avg_us,
                      (unsigned)ns.work_max_us, (unsigned)ns.gap_max_us);
    }
    shown = scr;
    last  = now;
}

void updateGauges() {
    unsigned long now = millis();
    logFrameTiming(now);

    static unsigned long lastHb = 0;
    if (now - lastHb >= 2000) {
        CanSnapshot hb = canGetSnapshot();
        // lv_mem_monitor reports LVGL's own pool (LV_MEM_SIZE), not the system
        // heap. updateGauges() already runs under the LVGL lock, which it needs.
        lv_mem_monitor_t lvmem;
        lv_mem_monitor(&lvmem);
        Serial.printf("[HB] valid=%d gear=%d rpm=%d temp=%.1f pump=%d stack=%d "
                      "lvFree=%u lvBiggest=%u lvUsed=%d%% lvFrag=%d%%\n",
                      hb.valid, hb.gear, hb.rpm, hb.radiatorTemp, hb.pumpDuty, hb.stackTarget,
                      (unsigned)lvmem.free_size, (unsigned)lvmem.free_biggest_size,
                      (int)lvmem.used_pct, (int)lvmem.frag_pct);
        lastHb = now;
    }

    CanSnapshot can = canGetSnapshot();

    // The pump target is display-owned (Screen4 slider), not received over CAN,
    // so the dash blip and zone bands have to track it even while the bus is
    // quiet — above the validity gate, or they'd sit at the default (82) until
    // a node powers up.
    static int shown_target = INT_MIN;
    int target = canGetPumpTarget();
    if (target != shown_target) {
        shown_target = target;
        ui_quadrant_gauge_set_blip(&ui_engine_quadrant, target);
        ui_quadrant_gauge_set_zones(&ui_engine_quadrant, target - 10, target + 4, target + 12,
                                    ENGINE_ZONE_COLORS);
    }

    if (!can.valid) {
        return;
    }

    // Update temperature gauges (main screen: eng/dallas/radout) and cooling arcs.
    // All updates go through step_unit(), so nothing repaints until the value
    // has actually changed by a whole °C.
    if (now - last_temp_update >= TEMP_UPDATE_MS) {
        char buf[8];

        static int shown_engine = INT_MIN;
        if (step_unit(can.engineTemp, &shown_engine)) {
            lv_arc_set_value(ui_Screen4_engine_arc, shown_engine);
            snprintf(buf, sizeof(buf), "%d", shown_engine);
            lv_label_set_text(ui_Screen4_engine_label, buf);
            ui_quadrant_gauge_set_value(&ui_engine_quadrant, shown_engine);
        }

        static int shown_radiator = INT_MIN;
        if (step_unit(can.radiatorTemp, &shown_radiator)) {
            lv_bar_set_value(ui_Screen4_temp_gauge, shown_radiator, LV_ANIM_OFF);
            lv_arc_set_value(ui_Screen4_radiator_arc, shown_radiator);
            snprintf(buf, sizeof(buf), "%d", shown_radiator);
            lv_label_set_text(ui_Screen4_radiator_label, buf);
        }

        static int shown_radout = INT_MIN;
        if (step_unit(can.radOutTemp, &shown_radout)) {
            lv_arc_set_value(ui_Screen4_radout_arc, shown_radout);
            snprintf(buf, sizeof(buf), "%d", shown_radout);
            lv_label_set_text(ui_Screen4_radout_label, buf);
        }

        static int shown_pump_duty = INT_MIN;
        if (step_unit((float)can.pumpDuty, &shown_pump_duty)) {
            lv_arc_set_value(ui_Screen4_pump_arc, shown_pump_duty);
            snprintf(buf, sizeof(buf), "%d", shown_pump_duty);
            lv_label_set_text(ui_Screen4_pump_label, buf);
            ui_quadrant_gauge_set_value(&ui_pump_quadrant, shown_pump_duty);
        }
        last_temp_update = now;
    }

    // Fuel (can.fuel1) has no widget on any screen right now — the main-screen
    // bar it drove was removed pending a replacement. The CAN field is still
    // parsed in DisplayCan.h, so re-wiring is just a setter here.

    // Dial needles: hand over every reading; ui_needle.c moves the needle once
    // per display refresh.
    ui_needle_set_target(can.rpm);

    // Update RPM bars, readouts and shift lights
    if (now - last_rpm_update >= RPM_UPDATE_MS) {
        uint16_t rpmgaugevalue = can.rpm;

        lv_slider_set_value(ui_gaugerpm, rpmgaugevalue, LV_ANIM_OFF);
        ui_Screen6_set_rpm(rpmgaugevalue);
        ui_Screen7_set_rpm(rpmgaugevalue);
        ui_Screen8_set_rpm(rpmgaugevalue);
        ui_Screen9_set_rpm(rpmgaugevalue);
        ui_Screen10_set_rpm(rpmgaugevalue);

        static uint8_t rpm_color_state = 0; // 0=blue, 1=purple, 2=red
        uint8_t new_state = (rpmgaugevalue >= 12000) ? 2 : (rpmgaugevalue >= 10000) ? 1 : 0;
        if (new_state != rpm_color_state) {
            if      (new_state == 2) lv_obj_set_style_bg_color(ui_gaugerpm, lv_color_hex(0xFF0000), LV_PART_INDICATOR);
            else if (new_state == 1) lv_obj_set_style_bg_color(ui_gaugerpm, lv_color_hex(0xD569E6), LV_PART_INDICATOR);
            else                     lv_obj_set_style_bg_color(ui_gaugerpm, lv_color_hex(0x0EC7F0), LV_PART_INDICATOR);
            rpm_color_state = new_state;
        }

        static bool stage_1 = false;
        updateLEDPair(rpmgaugevalue, 6000, ui_Button7, ui_Button5, &stage_1);

        static bool stage_2 = false;
        updateLEDPair(rpmgaugevalue, 8000, ui_Button4, ui_Button6, &stage_2);

        static bool stage_3 = false;
        updateLEDPair(rpmgaugevalue, 10000, ui_Button2, ui_Button3, &stage_3);

        updateLEDFlash(rpmgaugevalue);
        last_rpm_update = now;
    }

    // Update gear indicator and stacked downshift display
    if (now - last_gear_update >= RPM_UPDATE_MS) {
        uint8_t gear        = can.gear;
        uint8_t stackTarget = can.stackTarget;

        if (gear != last_gear) {
            const char * text;
            char gearStr[2];
            if (gear == GEAR_NEUTRAL) {
                text = "N";
            } else if (gear >= GEAR_1 && gear <= GEAR_6) {
                snprintf(gearStr, sizeof(gearStr), "%d", gear);
                text = gearStr;
            } else if (gear == GEAR_BETWEEN) {
                text = "-";
            } else {
                text = "?";
            }
            lv_label_set_text(ui_gearnum, text);
            // Screen10's big centre gear digit — same text, always updated
            // regardless of which screen is on-panel (cheap: it's a label,
            // not a full-dial repaint like the RPM needles above).
            lv_label_set_text(ui_Screen10_gearnum, text);
            last_gear = gear;
        }

        // Stacked gears: only update when gear is settled (not BETWEEN/unknown).
        // Always show or clear — never leave a stale value on screen.
        if (gear >= GEAR_1 && gear <= GEAR_6) {
            if (stackTarget > 0 && stackTarget < gear) {
                char buf[16] = {};
                int pos = 0;
                for (uint8_t g = stackTarget; g < gear; g++) {
                    if (pos > 0) buf[pos++] = ' ';
                    buf[pos++] = '0' + g;
                }
                lv_label_set_text(ui_stackedgears, buf);
            } else {
                lv_label_set_text(ui_stackedgears, "");
            }
        }

        last_gear_update = now;
    }

    // Update node versions on Screen5 (2s interval, only when labels exist)
    static unsigned long lastVersionUpdate = 0;
    if (now - lastVersionUpdate >= 2000) {
        if (ui_Screen5_versionMain && can.versionMain > 0) {
            char buf[24];
            snprintf(buf, sizeof(buf), "Main: v%d", can.versionMain);
            lv_label_set_text(ui_Screen5_versionMain, buf);
        }
        if (ui_Screen5_versionRear && can.versionRear > 0) {
            char buf[24];
            snprintf(buf, sizeof(buf), "Rear: v%d", can.versionRear);
            lv_label_set_text(ui_Screen5_versionRear, buf);
        }
        lastVersionUpdate = now;
    }
}
