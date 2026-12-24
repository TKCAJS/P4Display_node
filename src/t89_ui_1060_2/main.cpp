/*
 * t89_ui_1060_2 — the real T89 dashboard (SquareLine screens, DSEG fonts,
 * GaugeUpdater) on the Guition JC1060P470C-I-W-Y ESP32-P4 7" board, driven by
 * the LVGL 9 glue (partial rendering straight into a 1024x600 landscape
 * framebuffer — this glass needs no rotation).
 *
 * NATIVE 1024x600. This tree started as a copy of src/t89_ui_1060 with that
 * tree's ui_scale.h shim flattened away: every coordinate here is a real
 * device pixel, so a number in the source is that many pixels on the glass.
 * The older trees are no longer kept in sync with this one and are not meant
 * to be diffed against it — src/t89_ui (4.3", 800x480) and src/t89_ui_1060
 * (the shimmed 1000x600-in-1024 version) are now separate projects.
 *
 * CAN is stubbed (see DisplayCan.h here): the snapshot animates from the
 * sensors.h simulators, so everything runs without a transceiver wired.
 * SD logging (SD_MMC) and pit mode (SoftAP + log viewer, C6 via ESP-Hosted)
 * are the real ported modules.
 *
 * Task layout: the glue's service task (core 0) drives lv_timer_handler();
 * Arduino loop() (core 1) services gauges/logger/pit server, mirroring the
 * S3 main.cpp's protocolTask+displayTask split.
 */

#include <Arduino.h>
#include "board_p4_1060.h"
#include "lvgl_glue.h"
#include "ui.h"
#include "GaugeUpdater.h"
#include "needle_fb.h"
#include "SDLogger.h"
#include "PitServer.h"

// Mirror the pit server's real state into the UI: the top-layer banner, and the
// SETTINGS switch that requested the change in the first place. Both are driven
// from pitServerIsActive() rather than from the switch, because a toggle is only
// queued by the UI and applied here in the protocol task a moment later.
static void pitOverlaySync(lv_obj_t** label) {
    bool on = pitServerIsActive();
    ui_Screen5_set_pit_state(on);
    if (on && !*label) {
        *label = lv_label_create(lv_layer_top());
        lv_label_set_text(*label,
            "PIT MODE  -  logging paused\n"
            "WiFi: " PIT_AP_SSID "  pass: " PIT_AP_PASS "\n"
            "http://" PIT_AP_IP_STR "/   (turn off in SETTINGS)");
        lv_obj_set_style_bg_color(*label, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(*label, LV_OPA_80, 0);
        lv_obj_set_style_text_color(*label, lv_color_white(), 0);
        lv_obj_set_style_pad_all(*label, 12, 0);
        lv_obj_set_style_radius(*label, 7, 0);
        lv_obj_align(*label, LV_ALIGN_TOP_MID, 0, 10);
    } else if (!on && *label) {
        lv_obj_delete(*label);
        *label = nullptr;
    }
}

void setup(void) {
    Serial.begin(115200);
    delay(200);
    Serial.println("\n[T89-P4] T89 dashboard UI port (stubbed CAN, SD_MMC log, pit mode)");

    if (board_p4_display_init() != ESP_OK) {
        Serial.println("[T89-P4] board_p4_display_init FAILED");
        return;
    }
    if (!lvgl_glue_start(true /* service task drives lv_timer_handler */)) {
        Serial.println("[T89-P4] lvgl_glue_start FAILED");
        return;
    }

    if (lvgl_glue_lock(0)) {
        ui_init();
        if (!needle_fb_init()) Serial.println("[T89-P4] needle_fb_init FAILED - the rev counter has no needle");
        lvgl_glue_unlock();
    }

    sdLoggerBegin();
    canBegin();
    Serial.println("[T89-P4] up — PIT MODE switch on the SETTINGS screen (or send 'p' on serial)");
}

void loop(void) {
    // Serial 'p' mirrors the SETTINGS switch — lets pit mode be exercised from
    // the host without touching the screen.
    while (Serial.available()) {
        const int c = Serial.read();
        if (c == 'p') pitServerRequestToggle();
        // '+' / '-' tune the needle inertia live; the default is in needle_fb.c.
        if (c == '+' || c == '-') {
            needle_fb_set_tau_ms(needle_fb_get_tau_ms() + (c == '+' ? 5 : -5));
            Serial.printf("[NEEDLE] tau=%d ms\n", needle_fb_get_tau_ms());
        }
    }

    canUpdate();
    sdLoggerUpdate();
    pitServerService();

    // Ahead of the LVGL lock, so a slow repaint does not hold up the needle.
    const CanSnapshot can = canGetSnapshot();
    if (can.valid) needle_fb_set_target(can.rpm);

    static lv_obj_t* pitLabel = nullptr;
    if (lvgl_glue_lock(0)) {
        updateGauges();
        pitOverlaySync(&pitLabel);
        lvgl_glue_unlock();
    }
    delay(5);
}
