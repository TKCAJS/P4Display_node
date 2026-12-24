#include "needle_raster.h"
#include <math.h>

static inline float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

// a = 0..32
static inline uint16_t blend565(uint16_t bg, uint16_t fg, uint32_t a)
{
    const uint32_t m = 0x07E0F81F;
    const uint32_t b = (bg | ((uint32_t)bg << 16)) & m;
    const uint32_t f = (fg | ((uint32_t)fg << 16)) & m;
    const uint32_t r = (b + (((f - b) * a) >> 5)) & m;
    return (uint16_t)(r | (r >> 16));
}

// Narrow [lo, hi] to the x for which min <= k * x + c <= max.
static inline void narrow(float k, float c, float min, float max, float * lo, float * hi)
{
    if(fabsf(k) < 1e-5f) {
        if(c < min || c > max) *hi = *lo - 1.0f;
        return;
    }
    float a = (min - c) / k, b = (max - c) / k;
    if(a > b) { const float t = a; a = b; b = t; }
    if(a > *lo) *lo = a;
    if(b < *hi) *hi = b;
}

void needle_raster_draw(uint16_t * fb, int w, int h, const needle_shape_t * s,
                        float angle, uint16_t color, needle_spans_t * out)
{
    const float ux = cosf(angle), uy = sinf(angle);
    const float ax = s->cx + ux * s->r0, ay = s->cy + uy * s->r0;
    const float len   = s->r1 - s->r0;
    const float by    = ay + uy * len;
    const float reach = s->half_width + 0.5f;   // furthest any coverage extends

    int y0 = (int)ceilf(fminf(ay, by) - reach);
    int y1 = (int)floorf(fmaxf(ay, by) + reach);
    if(y0 < 0)     y0 = 0;
    if(y1 > h - 1) y1 = h - 1;
    out->y0 = (int16_t)y0;
    out->y1 = (int16_t)y1;

    for(int y = y0; y <= y1; y++) {
        const float dy = (float)y - ay;

        // Along the needle t = dx*ux + dy*uy, across it p = dx*uy - dy*ux.
        float lo = -ax, hi = (float)(w - 1) - ax;
        narrow(ux, dy * uy, -0.5f, len + reach, &lo, &hi);
        narrow(uy, -dy * ux, -reach, reach, &lo, &hi);
        const int x0 = (int)ceilf(lo + ax), x1 = (int)floorf(hi + ax);
        out->x0[y] = (int16_t)x0;
        out->x1[y] = (int16_t)x1;

        uint16_t * px = fb + (int32_t)y * w;
        for(int x = x0; x <= x1; x++) {
            const float dx = (float)x - ax;
            const float t  = dx * ux + dy * uy;
            const float p  = dx * uy - dy * ux;
            const float over = t - len;
            const float dist = over > 0.0f ? sqrtf(over * over + p * p) : fabsf(p);
            const float cov  = clamp01(reach - dist) * clamp01(t + 0.5f);
            px[x] = blend565(px[x], color, (uint32_t)(cov * 32.0f + 0.5f));
        }
    }
}
