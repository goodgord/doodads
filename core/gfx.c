/* SPDX-License-Identifier: GPL-3.0-only */
#include "gfx.h"
#include "font.h"
#include "sound.h"
#include <string.h>
int qx0, qy0, qx1 = SCR, qy1 = SCR;
static float gx, gy, gs = 1.0f, ga = 1.0f;
void glaze(float a) { ga = a; }
void clip(int x0, int y0, int x1, int y1)
{
    qx0 = x0 < 0 ? 0 : x0;
    qy0 = y0 < 0 ? 0 : y0;
    qx1 = x1 > SCR ? SCR : x1;
    qy1 = y1 > SCR ? SCR : y1;
}
void rect(int x, int y, int w, int h, uint16_t c)
{
    int x1 = x + w > qx1 ? qx1 : x + w, y1 = y + h > qy1 ? qy1 : y + h;
    x = x < qx0 ? qx0 : x;
    for (y = y < qy0 ? qy0 : y; y < y1; y++)
        for (int i = x; i < x1; i++)
            app_fb[y * SCR + i] = c;
}
void box(int x, int y, int w, int h, uint16_t c)
{
    rect(x, y, w, 1, c), rect(x, y + h - 1, w, 1, c), rect(x, y, 1, h, c), rect(x + w - 1, y, 1, h, c);
}
int len(const char *s) { return (int)strlen(s); }
void text(int x, int y, const char *s, uint16_t c, int big)
{
    int w = big ? 8 : 6, h = big ? 16 : 12;
    for (; *s; s++, x += w) {
        int g = *s < 32 || *s > 126 ? 0 : *s - 32;
        for (int j = 0; j < h; j++) {
            int b = big ? FONT16[g][j] : FONT12[g][j];
            for (int i = 0; i < w; i++)
                if (b & 0x80 >> i)
                    rect(x + i, y + j, 1, 1, c);
        }
    }
}
void centre(int x, int y, const char *s, uint16_t c) { text(x - len(s) * 3, y, s, c, 0); }
void centre_big(int x, int y, const char *s, uint16_t c) { text(x - len(s) * 4, y, s, c, 1); }
void upward(int x, int y, const char *s, uint16_t c)
{
    int at = y + len(s) * 3;
    for (; *s; s++, at -= 6)
        for (int j = 0; j < 12; j++)
            for (int i = 0; i < 6; i++)
                if (FONT12[*s - 32][j] & 0x80 >> i)
                    rect(x + j, at - 1 - i, 1, 1, c);
}
void number(char *o, int v)
{
    char t[8];
    int n = 0;
    do
        t[n++] = (char)('0' + v % 10);
    while (v /= 10);
    while (n)
        *o++ = t[--n];
    *o = 0;
}
void join(char *o, const char *a, const char *b)
{
    while (*a)
        *o++ = *a++;
    while (*b)
        *o++ = *b++;
    *o = 0;
}
uint16_t mix(uint16_t a, uint16_t b, float t)
{
    int k = (int)((t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t) * 256.0f), j = 256 - k;
    return (uint16_t)((((a >> 11) * j + (b >> 11) * k) >> 8) << 11 | (((a >> 5 & 63) * j + (b >> 5 & 63) * k) >> 8) << 5 |
                      ((a & 31) * j + (b & 31) * k) >> 8);
}
#define sq(x) __builtin_sqrtf(x)
static float lo(float a, float b) { return a < b ? a : b; }
static float hi(float a, float b) { return a > b ? a : b; }
static float mag(float a) { return a < 0.0f ? -a : a; }
void pen(float x, float y, float s) { gx = x, gy = y, gs = s; }
/* each shape: the distance from its edge at every pixel of its frame, half a pixel of blend either side */
#define SHAPE(X0, Y0, X1, Y1, DIST)                                                                                          \
    do {                                                                                                                     \
        int ax = (int)hi((X0) - 1.0f, (float)qx0), ay = (int)hi((Y0) - 1.0f, (float)qy0);                                    \
        int bx = (int)lo((X1) + 2.0f, (float)qx1), by = (int)lo((Y1) + 2.0f, (float)qy1);                                    \
        for (int j = ay; j < by; j++)                                                                                        \
            for (int i = ax; i < bx; i++) {                                                                                  \
                const float px = (float)i + 0.5f, py = (float)j + 0.5f, d = (DIST);                                          \
                uint16_t *q = &app_fb[j * SCR + i];                                                                          \
                if (d <= -0.5f)                                                                                              \
                    *q = ga >= 1.0f ? c : mix(*q, c, ga);                                                                                                  \
                else if (d < 0.5f)                                                                                           \
                    *q = mix(*q, c, (0.5f - d) * ga);                                                                               \
            }                                                                                                                \
    } while (0)
void disc(float x, float y, float r, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, r *= gs;
    SHAPE(x - r, y - r, x + r, y + r, sq((px - x) * (px - x) + (py - y) * (py - y)) - r);
}
void oval(float x, float y, float rx, float ry, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, rx = hi(rx * gs, 0.3f), ry = hi(ry * gs, 0.3f);
    SHAPE(x - rx, y - ry, x + rx, y + ry,
          (sq((px - x) * (px - x) / (rx * rx) + (py - y) * (py - y) / (ry * ry)) - 1.0f) * lo(rx, ry));
}
void ring(float x, float y, float r, float w, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, r *= gs, w *= gs * 0.5f;
    SHAPE(x - r - w, y - r - w, x + r + w, y + r + w, mag(sq((px - x) * (px - x) + (py - y) * (py - y)) - r) - w);
}
static float seg(float px, float py, float x0, float y0, float x1, float y1)
{
    float dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy, t = l > 0.0f ? ((px - x0) * dx + (py - y0) * dy) / l : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    dx = px - x0 - t * dx, dy = py - y0 - t * dy;
    return sq(dx * dx + dy * dy);
}
void line(float x0, float y0, float x1, float y1, float w, uint16_t c)
{
    x0 = gx + x0 * gs, y0 = gy + y0 * gs, x1 = gx + x1 * gs, y1 = gy + y1 * gs, w *= gs * 0.5f;
    SHAPE(lo(x0, x1) - w, lo(y0, y1) - w, hi(x0, x1) + w, hi(y0, y1) + w, seg(px, py, x0, y0, x1, y1) - w);
}
static float corner(float dx, float dy, float r)
{
    float a = hi(dx, 0.0f), b = hi(dy, 0.0f);
    return sq(a * a + b * b) + lo(hi(dx, dy), 0.0f) - r;
}
void slab(float x, float y, float w, float h, float r, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, w *= gs * 0.5f, h *= gs * 0.5f, r = lo(r * gs, lo(w, h));
    SHAPE(x - w, y - h, x + w, y + h, corner(mag(px - x) - w + r, mag(py - y) - h + r, r));
}
static float edges(const float *p, const float *n, float x, float y)
{
    float d = -1e9f;
    for (int k = 0; k < 4; k++)
        d = hi(d, (x - p[k * 2]) * n[k * 2] + (y - p[k * 2 + 1]) * n[k * 2 + 1]);
    return d;
}
void quad(const float o[8], uint16_t c)
{
    float p[8], n[8], x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int k = 0; k < 4; k++) {
        p[k * 2] = gx + o[k * 2] * gs, p[k * 2 + 1] = gy + o[k * 2 + 1] * gs;
        x0 = lo(x0, p[k * 2]), x1 = hi(x1, p[k * 2]), y0 = lo(y0, p[k * 2 + 1]), y1 = hi(y1, p[k * 2 + 1]);
    }
    for (int k = 0; k < 4; k++) {                          /* each side's normal, outwards */
        int m = (k + 1) & 3;
        float dx = p[m * 2] - p[k * 2], dy = p[m * 2 + 1] - p[k * 2 + 1], l = sq(dx * dx + dy * dy);
        l = l > 0.0f ? 1.0f / l : 0.0f;
        n[k * 2] = dy * l, n[k * 2 + 1] = -dx * l;
    }
    SHAPE(x0, y0, x1, y1, edges(p, n, px, py));
}
void arc(float x, float y, float rx, float ry, float a0, float a1, float w, uint16_t c)
{
    float ox = 0.0f, oy = 0.0f;
    for (int i = 0; i <= 12; i++) {
        float a = a0 + (a1 - a0) * (float)i / 12.0f, nx = x + rx * sound_sin(a + 1.25f), ny = y + ry * sound_sin(a + 1.0f);
        if (i)
            line(ox, oy, nx, ny, w, c);
        ox = nx, oy = ny;
    }
}
