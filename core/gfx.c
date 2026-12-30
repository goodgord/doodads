/* SPDX-License-Identifier: GPL-3.0-only */
#include "gfx.h"
#include "font.h"
#include "sound.h"
#include <string.h>
int qx0, qy0, qx1 = SCR, qy1 = SCR;
int gfx_first, gfx_y0, gfx_quiet, gfx_paint;
uint16_t *gfx_px;
static float gx, gy, gs = 1.0f, ga = 1.0f;
static float lo(float a, float b) { return a < b ? a : b; }
static float hi(float a, float b) { return a > b ? a : b; }
void glaze(float a) { ga = a; }

/* ---- what is in each tile ---- */
#define TW 20
#define TH 20
#define NX (SCR / TW)
#define NY (SCR / TH)
_Static_assert(STRIP % TH == 0, "a strip is whole tiles");
static uint32_t want[NY][NX], have[NY][NX];                /* what the page puts there now; what was painted last */
static uint32_t (*sum)[NX] = want;
static clip_t win = {0, 0, SCR, SCR}, cl = {0, 0, SCR, SCR};   /* the part being painted; the clip as set */
static uint32_t cl_sum;
static struct { int on, x, y; clip_t win; uint32_t h; } sm;    /* drawing what gfx_small makes smaller */
static uint32_t stir(uint32_t a, uint32_t b)
{
    a = (a ^ b) * 0x9E3779B1u;
    return a ^ a >> 15;
}
uint32_t gfx_sum(const void *p, int n)
{
    const uint8_t *b = p;
    uint32_t h = 1;
    for (; n >= 4; n -= 4, b += 4) {
        uint32_t w;
        memcpy(&w, b, 4);
        h = stir(h, w);
    }
    for (; n > 0; n--)
        h = stir(h, *b++);
    return h;
}
int gfx_see(int x0, int y0, int x1, int y1, uint32_t h)
{
    x0 = x0 < qx0 ? qx0 : x0, y0 = y0 < qy0 ? qy0 : y0, x1 = x1 > qx1 ? qx1 : x1, y1 = y1 > qy1 ? qy1 : y1;
    if (x0 >= x1 || y0 >= y1)
        return 0;
    h = stir(h, cl_sum);
    if (sm.on) {                                           /* where that is once it is smaller */
        h = stir(h, sm.h);
        x0 = sm.x + x0 * SMALL / SCR - 1, x1 = sm.x + x1 * SMALL / SCR + 2, y0 = sm.y + y0 * SMALL / SCR - 1, y1 = sm.y + y1 * SMALL / SCR + 2;
        x0 = x0 < sm.win.x0 ? sm.win.x0 : x0, y0 = y0 < sm.win.y0 ? sm.win.y0 : y0;
        x1 = x1 > sm.win.x1 ? sm.win.x1 : x1, y1 = y1 > sm.win.y1 ? sm.win.y1 : y1;
        if (x0 >= x1 || y0 >= y1)
            return 0;
    }
    for (int j = y0 / TH; j <= (y1 - 1) / TH; j++)
        for (int i = x0 / TW; i <= (x1 - 1) / TW; i++)
            sum[j][i] = stir(sum[j][i], h);
    return gfx_paint;
}
void clip_to(clip_t c)
{
    cl = c;
    if (!gfx_quiet)
        cl_sum = gfx_sum(&cl, sizeof cl);
    qx0 = c.x0 < win.x0 ? win.x0 : c.x0;
    qy0 = c.y0 < win.y0 ? win.y0 : c.y0;
    qx1 = c.x1 > win.x1 ? win.x1 : c.x1;
    qy1 = c.y1 > win.y1 ? win.y1 : c.y1;
}
void clip(int x0, int y0, int x1, int y1) { clip_to((clip_t){x0, y0, x1, y1}); }
clip_t clip_now(void) { return cl; }
void clip_in(int x0, int y0, int x1, int y1)
{
    clip(x0 > cl.x0 ? x0 : cl.x0, y0 > cl.y0 ? y0 : cl.y0, x1 < cl.x1 ? x1 : cl.x1, y1 < cl.y1 ? y1 : cl.y1);
}
void gfx_forget(void) { memset(have, 0, sizeof have); }
int gfx_frame(void (*page)(void), uint16_t *strip, int most)
{
    static int from;                                       /* the row of tiles to begin at: where the last frame left off */
    int n = 0;
    memset(want, 0, sizeof want);
    sum = want, gfx_paint = 0, gfx_first = 1;
    win = (clip_t){0, 0, SCR, SCR};
    clip(0, 0, SCR, SCR);
    page();
    gfx_first = 0, gfx_paint = 1, gfx_px = strip, sum = have;
    for (int k = 0, j = from; k < NY; k++, j = (j + 1) % NY)
        for (int i = 0; i < NX; i++) {
            int i1 = i, j1 = j + 1;
            if (want[j][i] == have[j][i])
                continue;
            if (most && n >= most) {
                from = j;
                return n;
            }
            while (i1 < NX && want[j][i1] != have[j][i1])
                i1++;
            for (int same = 1; j1 < NY && (j1 - j) * TH < STRIP; j1++) {       /* the rows below too, if all of it changed there */
                for (int m = i; m < i1; m++)
                    same &= want[j1][m] != have[j1][m];
                if (!same)
                    break;
            }
            for (int y = j; y < j1; y++)
                memset(&have[y][i], 0, (size_t)(i1 - i) * sizeof have[0][0]);
            win = (clip_t){i * TW, j * TH, i1 * TW, j1 * TH};
            gfx_y0 = win.y0;
            clip(0, 0, SCR, SCR);
            page();                                        /* (adds up have as it goes: what is painted, if a note came in between) */
            app_show(win.x0, win.y0, win.x1 - win.x0, win.y1 - win.y0, &PX(win.x0, win.y0));
            n += (win.x1 - win.x0) * (win.y1 - win.y0);
            i = i1 - 1;
        }
    from = 0;
    return n;
}
/* each pixel of the small picture is the mean of what it covers in the large one */
void gfx_small(void (*f)(const void *), const void *q, int x0, int y0, float dim, uint16_t *room)
{
    static uint8_t at[SMALL], w[SMALL][3];
    const clip_t win0 = win, cl0 = cl;
    const int paint = gfx_paint, quiet = gfx_quiet, row0 = gfx_y0;
    const int i0 = x0 < qx0 ? qx0 - x0 : 0, i1 = x0 + SMALL > qx1 ? qx1 - x0 : SMALL;
    const int j0 = y0 < qy0 ? qy0 - y0 : 0, j1 = y0 + SMALL > qy1 ? qy1 - y0 : SMALL;
    uint16_t *const to = gfx_px;
    int32_t where[3] = {x0, y0, (int32_t)(dim * 4096.0f)};
    if (i0 >= i1 || j0 >= j1)
        return;
    if (!w[0][0])
        for (int i = 0; i < SMALL; i++) {
            const int a = i * SCR, b = a + SCR;            /* in 1/SMALL of a pixel */
            int left = 256;
            at[i] = (uint8_t)(a / SMALL);
            for (int k = 0; k < 3; k++) {
                const int p = (at[i] + k) * SMALL, l = p > a ? p : a, h = p + SMALL < b ? p + SMALL : b;
                const int v = h > l ? ((h - l) * 256 + SCR / 2) / SCR : 0;
                w[i][k] = (uint8_t)(v < left ? v : left);
                left -= w[i][k];
            }
            w[i][0] = (uint8_t)(w[i][0] + left);
        }
    /* what is in it */
    sm.x = x0, sm.y = y0, sm.win = (clip_t){qx0, qy0, qx1, qy1}, sm.h = gfx_sum(where, sizeof where), sm.on = 1;
    win = (clip_t){0, 0, SCR, SCR};
    gfx_paint = 0;
    clip(0, 0, SCR, SCR);
    f(q);
    sm.on = 0;
    if (paint) {
        gfx_paint = 1, gfx_quiet = 1, gfx_px = room;
        for (int j = j0, m; j < j1; j = m) {
            for (m = j + 1; m < j1 && at[m] + 3 - at[j] <= SMALL_ROOM; m++) {}
            gfx_y0 = at[j];
            win = (clip_t){at[i0], at[j], at[i1 - 1] + 3 > SCR ? SCR : at[i1 - 1] + 3, at[m - 1] + 3 > SCR ? SCR : at[m - 1] + 3};
            clip(0, 0, SCR, SCR);
            f(q);
            for (int y = j; y < m; y++)
                for (int x = i0; x < i1; x++) {
                    uint32_t R = 0, G = 0, B = 0;
                    for (int b = 0; b < 3; b++)
                        for (int a = 0; a < 3; a++) {
                            const uint32_t k = (uint32_t)w[y][b] * w[x][a];
                            if (k) {
                                const uint32_t c = PX(at[x] + a, at[y] + b);
                                R += (c >> 11) * k, G += (c >> 5 & 63) * k, B += (c & 31) * k;
                            }
                        }
                    R = (R + 32768) >> 16 << 11 | (G + 32768) >> 16 << 5 | (B + 32768) >> 16;
                    to[(y0 + y - row0) * SCR + x0 + x] = dim > 0.004f ? mix((uint16_t)R, BACK, dim) : (uint16_t)R;
                }
        }
    }
    gfx_px = to, gfx_y0 = row0, gfx_paint = paint, gfx_quiet = quiet, win = win0;
    clip_to(cl0);
}

/* ---- shapes ---- */
void rect(int x, int y, int w, int h, uint16_t c)
{
    int x1 = x + w > qx1 ? qx1 : x + w, y1 = y + h > qy1 ? qy1 : y + h;
    if (!SEE(x, y, x + w, y + h, gfx_sum((int[]){x, y, w, h, c}, 20)))
        return;
    x = x < qx0 ? qx0 : x;
    for (y = y < qy0 ? qy0 : y; y < y1; y++)
        for (int i = x; i < x1; i++)
            PX(i, y) = c;
}
void box(int x, int y, int w, int h, uint16_t c)
{
    rect(x, y, w, 1, c), rect(x, y + h - 1, w, 1, c), rect(x, y, 1, h, c), rect(x + w - 1, y, 1, h, c);
}
int len(const char *s) { return (int)strlen(s); }
void text(int x, int y, const char *s, uint16_t c, int big)
{
    int w = big ? 8 : 6, h = big ? 16 : 12;
    if (!SEE(x, y, x + len(s) * w, y + h, stir(gfx_sum(s, len(s)), gfx_sum((int[]){x, y, big, c}, 16))))
        return;
    gfx_quiet++;
    for (; *s; s++, x += w) {
        if (x >= qx1 || x + w <= qx0)
            continue;
        int g = *s < 32 || *s > 126 ? 0 : *s - 32;
        for (int j = 0; j < h; j++) {
            int b = big ? FONT16[g][j] : FONT12[g][j];
            for (int i = 0; i < w; i++)
                if (b & 0x80 >> i)
                    rect(x + i, y + j, 1, 1, c);
        }
    }
    gfx_quiet--;
}
void centre(int x, int y, const char *s, uint16_t c) { text(x - len(s) * 3, y, s, c, 0); }
void centre_big(int x, int y, const char *s, uint16_t c) { text(x - len(s) * 4, y, s, c, 1); }
void upward(int x, int y, const char *s, uint16_t c)
{
    int at = y + len(s) * 3;
    if (!SEE(x, at - len(s) * 6, x + 12, at, stir(gfx_sum(s, len(s)), gfx_sum((int[]){x, y, c, -1}, 16))))
        return;
    gfx_quiet++;
    for (; *s; s++, at -= 6)
        for (int j = 0; j < 12; j++)
            for (int i = 0; i < 6; i++)
                if (FONT12[*s - 32][j] & 0x80 >> i)
                    rect(x + j, at - 1 - i, 1, 1, c);
    gfx_quiet--;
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
static float mag(float a) { return a < 0.0f ? -a : a; }
void pen(float x, float y, float s) { gx = x, gy = y, gs = s; }
/* each shape: the distance from its edge at every pixel of its frame, half a pixel of blend either side */
#define SHAPE(X0, Y0, X1, Y1, DIST, ...)                                                                                          \
    do {                                                                                                                     \
        int ax = (int)hi((X0) - 1.0f, (float)qx0), ay = (int)hi((Y0) - 1.0f, (float)qy0);                                    \
        int bx = (int)lo((X1) + 2.0f, (float)qx1), by = (int)lo((Y1) + 2.0f, (float)qy1); \
        if (ax >= bx || ay >= by || !SEE(ax, ay, bx, by, gfx_sum((float[]){__VA_ARGS__, ga, (float)c}, sizeof(float[]){__VA_ARGS__, ga, (float)c})))  \
            break; \
        for (int j = ay; j < by; j++)                                                                                        \
            for (int i = ax; i < bx; i++) {                                                                                  \
                const float px = (float)i + 0.5f, py = (float)j + 0.5f, d = (DIST);                                          \
                uint16_t *q = &PX(i, j);                                                                          \
                if (d <= -0.5f)                                                                                              \
                    *q = ga >= 1.0f ? c : mix(*q, c, ga);                                                                                                  \
                else if (d < 0.5f)                                                                                           \
                    *q = mix(*q, c, (0.5f - d) * ga);                                                                               \
            }                                                                                                                \
    } while (0)
void disc(float x, float y, float r, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, r *= gs;
    SHAPE(x - r, y - r, x + r, y + r, sq((px - x) * (px - x) + (py - y) * (py - y)) - r, 1.0f, x, y, r);
}
void oval(float x, float y, float rx, float ry, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, rx = hi(rx * gs, 0.3f), ry = hi(ry * gs, 0.3f);
    SHAPE(x - rx, y - ry, x + rx, y + ry,
          (sq((px - x) * (px - x) / (rx * rx) + (py - y) * (py - y) / (ry * ry)) - 1.0f) * lo(rx, ry), 2.0f, x, y, rx, ry);
}
void ring(float x, float y, float r, float w, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, r *= gs, w *= gs * 0.5f;
    SHAPE(x - r - w, y - r - w, x + r + w, y + r + w, mag(sq((px - x) * (px - x) + (py - y) * (py - y)) - r) - w, 3.0f, x, y, r, w);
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
    SHAPE(lo(x0, x1) - w, lo(y0, y1) - w, hi(x0, x1) + w, hi(y0, y1) + w, seg(px, py, x0, y0, x1, y1) - w, 4.0f, x0, y0, x1, y1, w);
}
static float corner(float dx, float dy, float r)
{
    float a = hi(dx, 0.0f), b = hi(dy, 0.0f);
    return sq(a * a + b * b) + lo(hi(dx, dy), 0.0f) - r;
}
void slab(float x, float y, float w, float h, float r, uint16_t c)
{
    x = gx + x * gs, y = gy + y * gs, w *= gs * 0.5f, h *= gs * 0.5f, r = lo(r * gs, lo(w, h));
    SHAPE(x - w, y - h, x + w, y + h, corner(mag(px - x) - w + r, mag(py - y) - h + r, r), 5.0f, x, y, w, h, r);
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
    SHAPE(x0, y0, x1, y1, edges(p, n, px, py), 6.0f, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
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
