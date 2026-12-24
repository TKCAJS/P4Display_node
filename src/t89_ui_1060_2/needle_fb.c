#include "needle_fb.h"
#include "ui.h"
#include "board_p4_1060.h"

#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <math.h>
#include <string.h>

#define W               BOARD_P4_LCD_H_RES
#define H               BOARD_P4_LCD_V_RES
#define DEG2RAD         0.017453292f
#define CACHE_LINE      64
#define LATE_US         24000       // 1.5 panel refreshes
#define MAX_RECTS       16

// Default inertia. In a simulated 20 ms RPM feed with noise this lags ~30 ms;
// halving it nearly doubles how unevenly the needle steps, and neither a second
// filter stage nor gliding between samples did much better at the same lag.
#define DEFAULT_TAU_MS  30
#define MAX_STEP_US     100000      // a longer gap is a stall, not motion

// Above loop() on the same core; LVGL has the other one.
#define TASK_CORE       1
#define TASK_PRIO       5

typedef struct {
    lv_area_t a[MAX_RECTS];
    int       n;
} rects_t;

static const needle_fb_dial_t * const s_dials[] = {
    &ui_Screen6_dial, &ui_Screen8_dial, &ui_Screen9_dial, &ui_Screen10_dial,
};
#define DIAL_CNT (sizeof(s_dials) / sizeof(s_dials[0]))
static needle_sprite_t   s_sprites[DIAL_CNT];   // drawable copies of their images

static uint16_t *        s_bg;          // LVGL's picture, without the needle
static SemaphoreHandle_t s_mutex;       // held while composing or changing mode
static portMUX_TYPE      s_lock = portMUX_INITIALIZER_UNLOCKED;     // s_dirty, s_stats

// Written under s_mutex by the LVGL task.
static int               s_dial = -1;   // index of the dial shown, -1 = LVGL owns the panel
static bool              s_bg_ready;    // s_bg holds a complete picture of it

static rects_t           s_pending;     // LVGL task only: areas of the refresh in progress
static rects_t           s_dirty[2];    // per framebuffer: where it is behind s_bg
static needle_spans_t    s_drawn[2];    // per framebuffer: the needle it contains

static volatile float    s_target;
static volatile int      s_tau_ms = DEFAULT_TAU_MS;
static struct {
    uint32_t frames, late, work_max, gap_max;
    uint64_t work_sum;
} s_stats;

/* ------------------------------------------------------------------ */

static void rects_add(rects_t * r, const lv_area_t * a)
{
    if(r->n < MAX_RECTS) {
        r->a[r->n++] = *a;
        return;
    }
    // Full: grow the last one. Copies more than needed, never less.
    lv_area_t * l = &r->a[MAX_RECTS - 1];
    l->x1 = LV_MIN(l->x1, a->x1);
    l->y1 = LV_MIN(l->y1, a->y1);
    l->x2 = LV_MAX(l->x2, a->x2);
    l->y2 = LV_MAX(l->y2, a->y2);
}

// Write a run of framebuffer pixels back to PSRAM, where the panel reads them.
static void sync_px(uint16_t * p, size_t count)
{
    const uintptr_t from = (uintptr_t)p & ~(uintptr_t)(CACHE_LINE - 1);
    const uintptr_t to   = ((uintptr_t)(p + count) + CACHE_LINE - 1) & ~(uintptr_t)(CACHE_LINE - 1);
    esp_cache_msync((void *)from, to - from, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
}

static void restore_rect(uint16_t * fb, const lv_area_t * a)
{
    const size_t w = (size_t)(a->x2 - a->x1 + 1);
    if(w == W) {
        const size_t off = (size_t)a->y1 * W, n = (size_t)(a->y2 - a->y1 + 1) * W;
        memcpy(fb + off, s_bg + off, n * 2);
        sync_px(fb + off, n);
        return;
    }
    for(int32_t y = a->y1; y <= a->y2; y++) {
        const size_t off = (size_t)y * W + a->x1;
        memcpy(fb + off, s_bg + off, w * 2);
        sync_px(fb + off, w);
    }
}

static void restore_spans(uint16_t * fb, const needle_spans_t * s)
{
    for(int y = s->y0; y <= s->y1; y++) {
        if(s->x1[y] < s->x0[y]) continue;
        const size_t off = (size_t)y * W + s->x0[y], n = (size_t)(s->x1[y] - s->x0[y] + 1);
        memcpy(fb + off, s_bg + off, n * 2);
        sync_px(fb + off, n);
    }
}

static void sync_spans(uint16_t * fb, const needle_spans_t * s)
{
    for(int y = s->y0; y <= s->y1; y++) {
        if(s->x1[y] >= s->x0[y]) sync_px(fb + (size_t)y * W + s->x0[y], (size_t)(s->x1[y] - s->x0[y] + 1));
    }
}

static uint16_t zone_color565(float rpm)
{
    const uint32_t c = (rpm >= RPM_GAUGE_REDLINE) ? 0xFF2A2A
                       : (rpm >= RPM_GAUGE_AMBER) ? 0xFFB020
                       : 0xE8E8F0;
    return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

/* ------------------------------------------------------------------ */

// Where a needle at `rpm` is `dt_us` later.
static float ease(float rpm, float target, int64_t dt_us)
{
    if(dt_us > MAX_STEP_US) dt_us = MAX_STEP_US;
    rpm += (target - rpm) * (1.0f - expf(-(float)dt_us / (1000.0f * s_tau_ms)));
    return (fabsf(target - rpm) < 5.0f) ? target : rpm;
}

static void draw_needle(uint16_t * fb, float rpm, uint16_t color, needle_spans_t * out)
{
    const needle_fb_dial_t * d = s_dials[s_dial];
    const float angle = (d->rot_deg + d->sweep_deg * rpm / RPM_GAUGE_MAX) * DEG2RAD;
    if(d->image) needle_draw_sprite(fb, W, H, &d->mount, &s_sprites[s_dial], angle, out);
    else needle_draw_line(fb, W, H, &d->mount, &d->line, angle, color, out);
}

static void needle_task(void * arg)
{
    (void)arg;
    bool     showing = false, moving = false;
    float    rpm = 0.0f, shown_rpm = -1.0f;
    uint16_t shown_color = 0;
    int64_t  last_us = 0, last_present_us = 0;

    for(;;) {
        // After this the previously shown buffer is free to draw into.
        board_p4_wait_refresh(100);
        const int64_t t0 = esp_timer_get_time();

        xSemaphoreTake(s_mutex, portMAX_DELAY);
        if(s_dial < 0 || !s_bg_ready) {
            xSemaphoreGive(s_mutex);
            showing = false;
            continue;
        }

        const float target = s_target;
        if(!showing) {
            showing   = true;
            moving    = false;
            rpm       = target;     // open at the current RPM, no sweep from zero
            shown_rpm = -1.0f;
        }
        else rpm = ease(rpm, target, t0 - last_us);
        last_us = t0;

        uint16_t * fb = board_p4_get_framebuffer();
        const int  k  = board_p4_back_index();
        const uint16_t color = zone_color565(target);

        portENTER_CRITICAL(&s_lock);
        const rects_t dirty = s_dirty[k];
        s_dirty[k].n = 0;
        portEXIT_CRITICAL(&s_lock);

        if(dirty.n == 0 && rpm == shown_rpm && color == shown_color) {
            xSemaphoreGive(s_mutex);
            moving = false;
            continue;
        }

        for(int i = 0; i < dirty.n; i++) restore_rect(fb, &dirty.a[i]);
        restore_spans(fb, &s_drawn[k]);
        draw_needle(fb, rpm, color, &s_drawn[k]);
        sync_spans(fb, &s_drawn[k]);
        board_p4_swap();
        xSemaphoreGive(s_mutex);

        shown_rpm   = rpm;
        shown_color = color;

        const int64_t  now  = esp_timer_get_time();
        const uint32_t work = (uint32_t)(now - t0), gap = (uint32_t)(now - last_present_us);
        last_present_us = now;
        portENTER_CRITICAL(&s_lock);
        s_stats.frames++;
        s_stats.work_sum += work;
        if(work > s_stats.work_max) s_stats.work_max = work;
        if(moving) {
            if(gap > s_stats.gap_max) s_stats.gap_max = gap;
            if(gap > LATE_US) s_stats.late++;
        }
        portEXIT_CRITICAL(&s_lock);
        moving = (rpm != target);
    }
}

// Decides, before each LVGL refresh, who paints the panel.
static void refr_start_cb(lv_event_t * e)
{
    (void)e;
    int dial = -1;
    // Not during a slide: both screens are in motion then, a fixed needle is not.
    if(lv_display_get_screen_prev(NULL) == NULL && lv_screen_active() != NULL) {
        for(size_t i = 0; i < DIAL_CNT; i++) {
            if(*s_dials[i]->screen == lv_screen_active()) dial = (int)i;
        }
    }
    if(dial == s_dial) return;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_dial      = dial;
    s_bg_ready  = false;
    s_pending.n = 0;
    s_dirty[0].n = s_dirty[1].n = 0;
    s_drawn[0].y0 = s_drawn[1].y0 = 0;
    s_drawn[0].y1 = s_drawn[1].y1 = -1;
    xSemaphoreGive(s_mutex);

    // The new destination has none of the current picture: paint all of it.
    lv_obj_invalidate(lv_screen_active());
}

bool needle_fb_flush(const lv_area_t * area, const uint16_t * px, bool last)
{
    if(s_dial < 0) return false;

    const size_t w = (size_t)(area->x2 - area->x1 + 1);
    for(int32_t y = area->y1; y <= area->y2; y++, px += w) {
        memcpy(s_bg + (size_t)y * W + area->x1, px, w * 2);
    }
    rects_add(&s_pending, area);

    // Hand the areas over only once the refresh is complete, so half-updated
    // labels are not shown.
    if(last) {
        portENTER_CRITICAL(&s_lock);
        for(int i = 0; i < s_pending.n; i++) {
            rects_add(&s_dirty[0], &s_pending.a[i]);
            rects_add(&s_dirty[1], &s_pending.a[i]);
        }
        portEXIT_CRITICAL(&s_lock);
        s_pending.n = 0;
        s_bg_ready  = true;
    }
    return true;
}

void needle_fb_set_target(uint16_t rpm)
{
    s_target = (float)LV_MIN(rpm, RPM_GAUGE_MAX);
}

void needle_fb_set_tau_ms(int ms) { s_tau_ms = LV_CLAMP(5, ms, 200); }
int  needle_fb_get_tau_ms(void)   { return s_tau_ms; }

void needle_fb_take_stats(needle_fb_stats_t * out)
{
    portENTER_CRITICAL(&s_lock);
    out->frames      = s_stats.frames;
    out->late        = s_stats.late;
    out->work_max_us = s_stats.work_max;
    out->gap_max_us  = s_stats.gap_max;
    const uint64_t sum = s_stats.work_sum;
    memset(&s_stats, 0, sizeof(s_stats));
    portEXIT_CRITICAL(&s_lock);
    out->work_avg_us = out->frames ? (uint32_t)(sum / out->frames) : 0;
}

// Premultiplied copy of an ARGB8888 image, so drawing need not do it per pixel.
static bool sprite_create(const needle_fb_dial_t * d, needle_sprite_t * out)
{
    const lv_image_dsc_t * img = d->image;
    const size_t n = (size_t)img->header.w * img->header.h;
    if(img->header.cf != LV_COLOR_FORMAT_ARGB8888 || img->data_size != n * 4) return false;
    uint32_t * px = heap_caps_aligned_alloc(CACHE_LINE, n * 4, MALLOC_CAP_SPIRAM);
    if(px == NULL) return false;
    for(size_t i = 0; i < n; i++) {
        const uint8_t * s = img->data + i * 4;      // B, G, R, A
        const uint32_t  a = s[3];
        px[i] = (a << 24) | ((s[2] * a / 255) << 16) | ((s[1] * a / 255) << 8) | (s[0] * a / 255);
    }
    *out = (needle_sprite_t) {
        .px = px, .w = img->header.w, .h = img->header.h,
        .pivot_x = d->pivot_x, .pivot_y = d->pivot_y,
    };
    needle_sprite_measure(out);
    return true;
}

bool needle_fb_init(void)
{
    for(size_t i = 0; i < DIAL_CNT; i++) {
        if(s_dials[i]->image && !sprite_create(s_dials[i], &s_sprites[i])) return false;
    }
    s_bg    = heap_caps_aligned_alloc(CACHE_LINE, (size_t)W * H * 2, MALLOC_CAP_SPIRAM);
    s_mutex = xSemaphoreCreateMutex();
    if(!s_bg || !s_mutex || board_p4_refresh_events_init() != ESP_OK) return false;
    if(xTaskCreatePinnedToCore(needle_task, "needle", 4096, NULL, TASK_PRIO, NULL, TASK_CORE) != pdPASS)
        return false;
    lv_display_add_event_cb(lv_display_get_default(), refr_start_cb, LV_EVENT_REFR_START, NULL);
    return true;
}
