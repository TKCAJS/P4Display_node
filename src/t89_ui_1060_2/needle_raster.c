// The build is optimised for size; these loops run on every panel refresh.
#pragma GCC optimize("O3")

#include "needle_raster.h"
#include <math.h>
#include <stdbool.h>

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

// Premultiplied c over bg.
static inline uint16_t over565(uint16_t bg, uint32_t c)
{
    const uint32_t a = c >> 24, k = 256 - (a + (a >> 7));
    const uint32_t r5 = bg >> 11, g6 = (bg >> 5) & 0x3F, b5 = bg & 0x1F;
    uint32_t r = ((c >> 16) & 0xFF) + ((((r5 << 3) | (r5 >> 2)) * k) >> 8);
    uint32_t g = ((c >> 8) & 0xFF)  + ((((g6 << 2) | (g6 >> 4)) * k) >> 8);
    uint32_t b = (c & 0xFF)         + ((((b5 << 3) | (b5 >> 2)) * k) >> 8);
    if(r > 255) r = 255;
    if(g > 255) g = 255;
    if(b > 255) b = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// All four channels: p + (q - p) * f / 256
static inline uint32_t mix8888(uint32_t p, uint32_t q, uint32_t f)
{
    const uint32_t m = 0x00FF00FF, g = 256 - f;
    const uint32_t lo = (((p & m) * g + (q & m) * f) >> 8) & m;
    const uint32_t hi = (((p >> 8) & m) * g + ((q >> 8) & m) * f) & ~m;
    return lo | hi;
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

// The needle's own frame: t runs along it from the pivot, p across it
// (clockwise side positive). The box is t0..t1 by p0..p1.
typedef struct { float t0, t1, p0, p1; } box_t;

// Columns x0..x1 of row y that are inside the box; x1 < x0 if none.
static inline void box_row(int w, const needle_mount_t * m, float ux, float uy,
                           const box_t * b, int y, int * x0, int * x1)
{
    const float dy = (float)y - m->cy;
    float lo = -m->cx, hi = (float)(w - 1) - m->cx;
    narrow(ux, dy * uy, b->t0, b->t1, &lo, &hi);
    narrow(-uy, dy * ux, b->p0, b->p1, &lo, &hi);
    *x0 = (int)ceilf(lo + m->cx);
    *x1 = (int)floorf(hi + m->cx);
}

// Fill `out` with the pixels inside the box at this angle.
static void box_spans(int w, int h, const needle_mount_t * m, float ux, float uy,
                      const box_t * b, needle_spans_t * out)
{
    const float ya = fminf(b->t0 * uy, b->t1 * uy) + fminf(b->p0 * ux, b->p1 * ux);
    const float yb = fmaxf(b->t0 * uy, b->t1 * uy) + fmaxf(b->p0 * ux, b->p1 * ux);
    int y0 = (int)ceilf(m->cy + ya), y1 = (int)floorf(m->cy + yb);
    if(y0 < 0)     y0 = 0;
    if(y1 > h - 1) y1 = h - 1;
    out->y0 = (int16_t)y0;
    out->y1 = (int16_t)y1;

    for(int y = y0; y <= y1; y++) {
        int x0, x1;
        box_row(w, m, ux, uy, b, y, &x0, &x1);
        out->x0[y] = (int16_t)x0;
        out->x1[y] = (int16_t)x1;
    }
}

// How much of the needle shows at a pixel, given what lies on top. `bg` is the
// dial's own pixel there.
static inline float uncovered(const needle_mount_t * m, int x, int y, float dx, float dy, uint16_t bg)
{
    float v = 1.0f;
    const float d2 = dx * dx + dy * dy, r = m->hub_r;
    if(d2 < (r + 0.5f) * (r + 0.5f)) v = clamp01(sqrtf(d2) - r + 0.5f);

    for(int i = 0; i < NEEDLE_MAX_KEYS; i++) {
        const needle_rect_t * k = &m->keys[i];
        if(k->x1 > k->x0 && x >= k->x0 && x <= k->x1 && y >= k->y0 && y <= k->y1) {
            v *= 1.0f - clamp01(((float)(bg >> 11) - 3.0f) / 26.0f);
        }
    }
    return v;
}

void needle_draw_line(uint16_t * fb, int w, int h, const needle_mount_t * m,
                      const needle_line_t * line, float angle, uint16_t color,
                      needle_spans_t * out)
{
    const float ux = cosf(angle), uy = sinf(angle);
    const float reach = line->half_width + 0.5f;    // furthest any coverage extends
    const box_t box = { line->r0 - reach, line->r1 + reach, -reach, reach };
    box_spans(w, h, m, ux, uy, &box, out);

    for(int y = out->y0; y <= out->y1; y++) {
        const float dy = (float)y - m->cy;
        uint16_t * px = fb + (int32_t)y * w;
        for(int x = out->x0[y]; x <= out->x1[y]; x++) {
            const float dx = (float)x - m->cx;
            const float t  = dx * ux + dy * uy;
            const float p  = dy * ux - dx * uy;
            const float past = t > line->r1 ? t - line->r1 : t < line->r0 ? line->r0 - t : 0.0f;
            const float dist = past > 0.0f ? sqrtf(past * past + p * p) : fabsf(p);
            const float cov  = clamp01(reach - dist);
            if(cov <= 0.0f) continue;
            px[x] = blend565(px[x], color,
                             (uint32_t)(cov * uncovered(m, x, y, dx, dy, px[x]) * 32.0f + 0.5f));
        }
    }
}

// First and one-past-last picture column of slice i.
static inline int slice_col(const needle_sprite_t * s, int i) { return s->w * i / NEEDLE_SLICES; }

void needle_sprite_measure(needle_sprite_t * s)
{
    for(int i = 0; i < NEEDLE_SLICES; i++) {
        int r0 = s->h, r1 = -1;
        for(int y = 0; y < s->h; y++) {
            for(int x = slice_col(s, i); x < slice_col(s, i + 1); x++) {
                if(s->px[y * s->w + x] == 0) continue;
                if(y < r0) r0 = y;
                r1 = y;
            }
        }
        s->row0[i] = (int16_t)r0;
        s->row1[i] = (int16_t)r1;
    }
}

// Narrow each row of `out` from the whole picture to the slices that cross it.
static void sprite_spans(int w, const needle_mount_t * m, const needle_sprite_t * s,
                         float ux, float uy, const box_t * whole, needle_spans_t * out)
{
    for(int y = out->y0; y <= out->y1; y++) {
        out->x0[y] = (int16_t)w;
        out->x1[y] = -1;
    }
    for(int i = 0; i < NEEDLE_SLICES; i++) {
        if(s->row1[i] < s->row0[i]) continue;
        // One pixel wider all round: blending between pixels reaches that far.
        const box_t b = {
            fmaxf(whole->t0, (float)(slice_col(s, i) - 1) - s->pivot_x),
            fminf(whole->t1, (float)slice_col(s, i + 1) - s->pivot_x),
            fmaxf(whole->p0, (float)(s->row0[i] - 1) - s->pivot_y),
            fminf(whole->p1, (float)(s->row1[i] + 1) - s->pivot_y),
        };
        const float ya = fminf(b.t0 * uy, b.t1 * uy) + fminf(b.p0 * ux, b.p1 * ux);
        const float yb = fmaxf(b.t0 * uy, b.t1 * uy) + fmaxf(b.p0 * ux, b.p1 * ux);
        int y0 = (int)ceilf(m->cy + ya), y1 = (int)floorf(m->cy + yb);
        if(y0 < out->y0) y0 = out->y0;
        if(y1 > out->y1) y1 = out->y1;
        for(int y = y0; y <= y1; y++) {
            int x0, x1;
            box_row(w, m, ux, uy, &b, y, &x0, &x1);
            if(x1 < x0) continue;
            if(x0 < out->x0[y]) out->x0[y] = (int16_t)x0;
            if(x1 > out->x1[y]) out->x1[y] = (int16_t)x1;
        }
    }
}

void needle_draw_sprite(uint16_t * fb, int w, int h, const needle_mount_t * m,
                        const needle_sprite_t * s, float angle, needle_spans_t * out)
{
    const float ux = cosf(angle), uy = sinf(angle);
    // Only where all four neighbours of a sample exist: the picture's outermost
    // pixels are taken to be transparent or nearly so.
    const box_t box = { -s->pivot_x, (float)(s->w - 1) - s->pivot_x - 0.01f,
                        -s->pivot_y, (float)(s->h - 1) - s->pivot_y - 0.01f };
    box_spans(w, h, m, ux, uy, &box, out);
    sprite_spans(w, m, s, ux, uy, &box, out);

    bool any_key = false;
    for(int i = 0; i < NEEDLE_MAX_KEYS; i++) any_key |= m->keys[i].x1 > m->keys[i].x0;
    const float clear2 = (m->hub_r + 0.5f) * (m->hub_r + 0.5f);
    const int32_t du = (int32_t)lroundf(ux * 65536.0f), dv = (int32_t)lroundf(-uy * 65536.0f);
    const int32_t umax = (s->w - 1) * 65536 - 1, vmax = (s->h - 1) * 65536 - 1;

    for(int y = out->y0; y <= out->y1; y++) {
        const int x0 = out->x0[y], x1 = out->x1[y];
        const float dy = (float)y - m->cy, dx0 = (float)x0 - m->cx;
        int32_t u = (int32_t)((dx0 * ux + dy * uy + s->pivot_x) * 65536.0f);
        int32_t v = (int32_t)((dy * ux - dx0 * uy + s->pivot_y) * 65536.0f);
        uint16_t * px = fb + (int32_t)y * w;

        for(int x = x0; x <= x1; x++, u += du, v += dv) {
            // Rounding can step a hair over the edge at either end of a row.
            const int32_t uc = u < 0 ? 0 : u > umax ? umax : u;
            const int32_t vc = v < 0 ? 0 : v > vmax ? vmax : v;
            const uint32_t * p = s->px + (vc >> 16) * s->w + (uc >> 16);
            const uint32_t a = p[0], b = p[1], c = p[s->w], d = p[s->w + 1];
            if((a | b | c | d) == 0) continue;

            const uint32_t fu = (uint32_t)(uc >> 8) & 0xFF, fv = (uint32_t)(vc >> 8) & 0xFF;
            uint32_t col = mix8888(mix8888(a, b, fu), mix8888(c, d, fu), fv);

            const float dx = (float)x - m->cx;
            if(any_key || dx * dx + dy * dy < clear2) {
                col = mix8888(0, col, (uint32_t)(uncovered(m, x, y, dx, dy, px[x]) * 256.0f));
            }
            if(col >> 24) px[x] = over565(px[x], col);
        }
    }
}
