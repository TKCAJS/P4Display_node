// Anti-aliased, sub-pixel needle drawn straight into an RGB565 buffer.
// No LVGL or ESP dependency, so it can be compiled and checked on a PC.

#ifndef NEEDLE_RASTER_H
#define NEEDLE_RASTER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define NEEDLE_MAX_ROWS 600

// Coordinates are pixel centres: the middle of a 1024 px wide panel is 511.5.
typedef struct {
    float cx, cy;       // pivot
    float r0, r1;       // where the needle starts (square) and ends (rounded)
    float half_width;
} needle_shape_t;

// The pixels a needle touched: columns x0[y]..x1[y] on rows y0..y1, empty rows
// having x1 < x0. Starts out empty with y0 = 0, y1 = -1.
typedef struct {
    int16_t y0, y1;
    int16_t x0[NEEDLE_MAX_ROWS], x1[NEEDLE_MAX_ROWS];
} needle_spans_t;

// Blend the needle over `fb` (w * h pixels, h <= NEEDLE_MAX_ROWS). `angle` is
// in radians, clockwise from 3 o'clock. Fills `out` with what was touched.
void needle_raster_draw(uint16_t * fb, int w, int h, const needle_shape_t * s,
                        float angle, uint16_t color, needle_spans_t * out);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
