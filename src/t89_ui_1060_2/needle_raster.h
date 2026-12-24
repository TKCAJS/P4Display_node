// Anti-aliased, sub-pixel dial needles drawn straight into an RGB565 buffer.
// No LVGL or ESP dependency, so it can be compiled and checked on a PC.

#ifndef NEEDLE_RASTER_H
#define NEEDLE_RASTER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define NEEDLE_MAX_ROWS 600
#define NEEDLE_MAX_KEYS 2
#define NEEDLE_SLICES   16

typedef struct { int16_t x0, y0, x1, y1; } needle_rect_t;

// Where a needle turns and what lies on top of it. Coordinates are pixel
// centres: the middle of a 1024 px wide panel is 511.5.
typedef struct {
    float cx, cy;       // pivot
    float hub_r;        // the needle is hidden within this radius of the pivot
    // Areas whose lettering stays on top of the needle. The letters are told
    // from the dial by their red channel, so they must be white, amber or red
    // on a dark face. Unused entries are all zero.
    needle_rect_t keys[NEEDLE_MAX_KEYS];
} needle_mount_t;

// A plain bar with rounded ends. r0 is negative for a tail behind the pivot.
typedef struct {
    float r0, r1;
    float half_width;
} needle_line_t;

// A picture of a needle pointing right. Pixels are premultiplied 0xAARRGGBB;
// the pivot is in its pixel coordinates and may lie outside it. row0/row1 are
// the rows in use in each of NEEDLE_SLICES equal lengths of it, from
// needle_sprite_measure(), so the empty corners of the picture cost nothing.
typedef struct {
    const uint32_t * px;
    int   w, h;
    float pivot_x, pivot_y;
    int16_t row0[NEEDLE_SLICES], row1[NEEDLE_SLICES];
} needle_sprite_t;

// The pixels a needle touched: columns x0[y]..x1[y] on rows y0..y1, empty rows
// having x1 < x0. Starts out empty with y0 = 0, y1 = -1.
typedef struct {
    int16_t y0, y1;
    int16_t x0[NEEDLE_MAX_ROWS], x1[NEEDLE_MAX_ROWS];
} needle_spans_t;

// Fill in row0/row1 from the pixels. Call once, after setting px, w and h.
void needle_sprite_measure(needle_sprite_t * s);

// Blend a needle over `fb` (w * h pixels, h <= NEEDLE_MAX_ROWS), which must
// hold the finished dial without one. `angle` is in radians, clockwise from
// 3 o'clock. Fills `out` with what was touched.
void needle_draw_line(uint16_t * fb, int w, int h, const needle_mount_t * m,
                      const needle_line_t * line, float angle, uint16_t color,
                      needle_spans_t * out);
void needle_draw_sprite(uint16_t * fb, int w, int h, const needle_mount_t * m,
                        const needle_sprite_t * sprite, float angle,
                        needle_spans_t * out);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
