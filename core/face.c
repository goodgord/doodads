/* SPDX-License-Identifier: GPL-3.0-only */
/* The doodads' faceplates. Each is made as if by a different maker: its own materials, layout, lettering and knobs. The parts
 * that never move count as one thing to gfx.c, the plate; lamps, knobs and readings go on top. */
#include "gfx.h"
#include "sound.h"
#include <string.h>
#define H(x) C((x) >> 16 & 255, (x) >> 8 & 255, (x) & 255)
#define BLK_ H(0x000000)
static float cosr(float a) { return sound_sin(a + 1.25f); }                 /* turns: 0 right, 0.25 down */
static float sinr(float a) { return sound_sin(a + 1.0f); }
static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

/* ---- materials ---- */
static uint32_t hash(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}
static float rnd(int x, int y) { return (float)(hash(x, y) & 0xFFFF) * (1.0f / 65536.0f); }
static float cloud(float x, float y)                       /* smooth noise, 0..1 */
{
    int i = (int)x, j = (int)y;
    float u = x - (float)i, v = y - (float)j;
    u = u * u * (3.0f - 2.0f * u), v = v * v * (3.0f - 2.0f * v);
    float a = rnd(i, j) + (rnd(i + 1, j) - rnd(i, j)) * u, b = rnd(i, j + 1) + (rnd(i + 1, j + 1) - rnd(i, j + 1)) * u;
    return a + (b - a) * v;
}
/* one pixel of a 24-bit colour made lighter or darker by k, dithered down to the screen's 16 bits */
static void dot(int x, int y, uint32_t c, float k)
{
    static const uint8_t B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const float d = ((float)B[(y & 3) * 4 + (x & 3)] - 7.5f) * (1.0f / 16.0f);
    int r, g, b;
    if (x < qx0 || x >= qx1 || y < qy0 || y >= qy1)
        return;
    r = (int)((float)(c >> 16 & 255) * k + d * 8.0f), g = (int)((float)(c >> 8 & 255) * k + d * 4.0f), b = (int)((float)(c & 255) * k + d * 8.0f);
    r = r < 0 ? 0 : r > 255 ? 255 : r, g = g < 0 ? 0 : g > 255 ? 255 : g, b = b < 0 ? 0 : b > 255 ? 255 : b;
    PX(x, y) = C(r, g, b);
}
static uint32_t blend(uint32_t a, uint32_t b, float t)
{
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8)
        o |= (uint32_t)((float)(a >> s & 255) + ((float)(b >> s & 255) - (float)(a >> s & 255)) * t) << s;
    return o;
}
enum { M_PLAIN, M_PLASTIC, M_BRUSHED, M_WOOD, M_WOOD_UP, M_TWEED, M_HAMMER, M_CLOTH, M_BAKELITE };
static void sheet(int x, int y, int w, int h, uint32_t top, uint32_t bot, int mat)
{
    if (!SEE(x, y, x + w, y + h, gfx_sum((uint32_t[]){(uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, top, bot, (uint32_t)mat}, 28)))
        return;
    for (int j = y < qy0 ? qy0 - y : 0; j < h && y + j < qy1; j++)
        for (int i = x < qx0 ? qx0 - x : 0; i < w && x + i < qx1; i++) {
            const int X = x + i, Y = y + j;
            uint32_t c = blend(top, bot, (float)j / (float)h);
            float k = 1.0f;
            if (mat == M_PLASTIC)
                k = 0.975f + rnd(X, Y) * 0.05f;
            else if (mat == M_BRUSHED)
                k = 0.93f + cloud((float)X * 0.035f, (float)Y * 1.9f) * 0.10f + rnd(X >> 3, Y) * 0.04f;
            else if (mat == M_WOOD || mat == M_WOOD_UP) {
                float a = (float)(mat == M_WOOD ? X : Y), b = (float)(mat == M_WOOD ? Y : X);
                float g = b * 0.22f + cloud(a * 0.018f + 3.0f, b * 0.05f) * 5.0f;
                g -= (float)(int)g;
                k = 0.74f + (g < 0.8f ? g * 0.42f : (1.0f - g) * 1.68f) + cloud(a * 0.09f, b * 1.7f) * 0.16f;
            } else if (mat == M_TWEED) {
                k = ((X + Y) & 3) < 2 ? 1.06f : 0.86f;
                if ((X - Y + 480) % 14 < 3)
                    k *= 0.80f;
                k += rnd(X, Y) * 0.10f - 0.05f;
            } else if (mat == M_HAMMER) {
                float a = cloud((float)X * 0.42f, (float)Y * 0.42f), b = cloud((float)(X - 1) * 0.42f, (float)(Y - 1) * 0.42f);
                k = 1.0f + (a - b) * 0.50f + (a - 0.5f) * 0.06f;
            } else if (mat == M_CLOTH)
                k = ((X >> 1) + (Y >> 1)) & 1 ? 1.10f : (X & 1) ^ (Y & 1) ? 0.70f : 0.88f;
            else if (mat == M_BAKELITE)
                k = 0.86f + cloud((float)X * 0.03f + 9.0f, (float)Y * 0.05f + (float)X * 0.012f) * 0.30f;
            dot(X, Y, c, k);
        }
}
/* ---- parts ---- */
/* a soft shadow: solid under the shape, gone blur away from it. (Dithered: the screen has few dark shades) */
static void soft(float x, float y, float w, float h, float r, float blur, float a)
{
    static const uint8_t B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const float hw = w * 0.5f, hh = h * 0.5f, over = 1.0f / blur;
    int x0 = (int)(x - hw - blur), y0 = (int)(y - hh - blur), x1 = (int)(x + hw + blur) + 1, y1 = (int)(y + hh + blur) + 1;
    if (!SEE(x0, y0, x1, y1, gfx_sum((float[]){7.0f, x, y, w, h, r, blur, a}, 32)))
        return;
    x0 = x0 < qx0 ? qx0 : x0, y0 = y0 < qy0 ? qy0 : y0, x1 = x1 > qx1 ? qx1 : x1, y1 = y1 > qy1 ? qy1 : y1;
    r = r > hw ? hw : r, r = r > hh ? hh : r;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            float dx = (float)i + 0.5f - x, dy = (float)j + 0.5f - y, d;
            dx = (dx < 0.0f ? -dx : dx) - hw + r, dy = (dy < 0.0f ? -dy : dy) - hh + r;
            d = (dx > 0.0f && dy > 0.0f ? __builtin_sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r;
            d = 1.0f - (d < 0.0f ? 0.0f : d) * over;
            if (d <= 0.0f)
                continue;
            const uint16_t c = PX(i, j);
            const int k = (int)((1.0f - a * d * d) * 256.0f), q = B[(j & 3) * 4 + (i & 3)] * 16 + 8;
            PX(i, j) = (uint16_t)(((c >> 11) * k + q) >> 8 << 11 | ((c >> 5 & 63) * k + q) >> 8 << 5 | ((c & 31) * k + q) >> 8);
        }
}
static void screw(float x, float y, float r, float a)
{
    glaze(0.5f), disc(x, y + 1.0f, r + 0.8f, BLK_), glaze(1.0f);
    disc(x, y, r, H(0x8E9196)), disc(x - r * 0.15f, y - r * 0.2f, r * 0.75f, H(0xC9CCD0));
    line(x - cosr(a) * r * 0.7f, y - sinr(a) * r * 0.7f, x + cosr(a) * r * 0.7f, y + sinr(a) * r * 0.7f, 1.3f, H(0x3A3C40));
}
static void lamp(float x, float y, float r, uint32_t c, float on)
{
    const uint16_t lit = H(c);
    if (on > 0.03f) {
        glaze(on * 0.16f);
        disc(x, y, r * 3.0f, lit), disc(x, y, r * 2.2f, lit), disc(x, y, r * 1.6f, lit);
        glaze(1.0f);
    }
    disc(x, y, r + 0.8f, H(0x101012));
    disc(x, y, r, mix(mix(lit, BLK_, 0.72f), mix(lit, WHITE, 0.25f), on));
    glaze(0.35f + on * 0.5f), disc(x - r * 0.25f, y - r * 0.3f, r * 0.35f, WHITE), glaze(1.0f);
}
static void window(float x, float y, float w, float h, float r, uint32_t c)              /* a display let into the panel */
{
    glaze(0.45f), slab(x, y + 1.2f, w + 4.0f, h + 4.0f, r + 2.0f, WHITE), glaze(1.0f);
    slab(x, y, w + 4.0f, h + 4.0f, r + 2.0f, H(0x0B0B0D));
    slab(x, y, w, h, r, H(c));
}
/* turned metal: light in two opposite wedges, as a lathe leaves it */
static void turned(float x, float y, float r, uint32_t dark, uint32_t light)
{
    int x0 = (int)(x - r), y0 = (int)(y - r), n = (int)(r * 2.0f) + 2;
    if (!SEE(x0, y0, x0 + n, y0 + n, gfx_sum((float[]){8.0f, x, y, r, (float)dark, (float)light}, 24)))
        return;
    for (int j = y0 < qy0 ? qy0 - y0 : 0; j < n && y0 + j < qy1; j++)
        for (int i = x0 < qx0 ? qx0 - x0 : 0; i < n && x0 + i < qx1; i++) {
            float dx = (float)(x0 + i) + 0.5f - x, dy = (float)(y0 + j) + 0.5f - y, d2 = dx * dx + dy * dy;
            if (d2 > (r - 0.4f) * (r - 0.4f) || d2 < 0.01f)
                continue;
            float w = (dx * dx - dy * dy) / d2 * 0.35f - 2.0f * dx * dy / d2 * 0.75f;    /* brightest at 45 degrees */
            dot(x0 + i, y0 + j, blend(dark, light, clamp01(0.5f + w * 0.55f)), 1.0f);
        }
}
static void ticks(float x, float y, float r0, float r1, int n, float w, uint16_t c)
{
    for (int i = 0; i < n; i++) {
        float a = 0.375f + 0.75f * (float)i / (float)(n - 1);
        line(x + cosr(a) * r0, y + sinr(a) * r0, x + cosr(a) * r1, y + sinr(a) * r1, w, c);
    }
}
enum { K_DRUMBOX, K_SILVER, K_MOOG, K_BLUE, K_CHICKEN, K_LAB, K_RADIO, K_PEDAL };
static void knob(int style, float x, float y, float r, float f)
{
    const float a = 0.375f + f * 0.75f, c = cosr(a), s = sinr(a);
    soft(x + 1.0f, y + r * 0.22f, r * 1.7f, r * 1.7f, r, r * 0.7f, 0.55f);
    switch (style) {
    case K_DRUMBOX:                                        /* black, ribbed, an orange line */
        disc(x, y, r, H(0x141416));
        for (int i = 0; i < 18; i++) {
            float b = a + (float)i / 18.0f;
            line(x + cosr(b) * r * 0.8f, y + sinr(b) * r * 0.8f, x + cosr(b) * r * 0.97f, y + sinr(b) * r * 0.97f, 1.2f, H(0x3A3A3E));
        }
        disc(x, y, r * 0.74f, H(0x2C2C30)), disc(x - 0.6f, y - 0.9f, r * 0.66f, H(0x3C3C41)), disc(x, y, r * 0.60f, H(0x2A2A2E));
        line(x + c * r * 0.25f, y + s * r * 0.25f, x + c * r * 0.95f, y + s * r * 0.95f, 2.6f, H(0xFF7A2E));
        break;
    case K_SILVER:                                         /* small, bright, a black line */
        disc(x, y, r, H(0x55585C));
        for (int i = 0; i < 24; i++) {
            float b = a + (float)i / 24.0f;
            line(x + cosr(b) * r * 0.84f, y + sinr(b) * r * 0.84f, x + cosr(b) * r * 0.96f, y + sinr(b) * r * 0.96f, 1.0f, H(0xB8BBBF));
        }
        turned(x, y, r * 0.82f, 0x8F9397, 0xFAFBFC);
        line(x + c * r * 0.1f, y + s * r * 0.1f, x + c * r * 0.92f, y + s * r * 0.92f, 2.4f, H(0x141416));
        break;
    case K_MOOG:                                           /* a black skirt, a turned cap, a white line down the skirt */
        disc(x, y, r, H(0x070708)), disc(x, y - 0.5f, r * 0.95f, H(0x232327)), disc(x, y, r * 0.86f, H(0x131315));
        for (int i = 0; i < 12; i++) {
            float b = a + ((float)i + 0.5f) / 12.0f;
            disc(x + cosr(b) * r * 0.74f, y + sinr(b) * r * 0.74f, r * 0.08f, H(0x2E2E33));
        }
        turned(x, y, r * 0.58f, 0x77797E, 0xF2F3F5);
        ring(x, y, r * 0.58f, 1.0f, H(0x3B3C40));
        line(x + c * r * 0.66f, y + s * r * 0.66f, x + c * r * 0.98f, y + s * r * 0.98f, 2.4f, WHITE);
        break;
    case K_BLUE:                                           /* deep blue, a pale cap */
        disc(x, y, r, H(0x0B1230)), disc(x, y, r * 0.93f, H(0x22357C)), disc(x, y + 0.5f, r * 0.78f, H(0x16235A));
        disc(x, y, r * 0.60f, H(0x5E8BE0)), disc(x - 0.8f, y - 1.2f, r * 0.48f, H(0x8FB4F5));
        line(x + c * r * 0.2f, y + s * r * 0.2f, x + c * r * 0.93f, y + s * r * 0.93f, 2.4f, WHITE);
        break;
    case K_CHICKEN: {                                      /* brown bakelite, a beak pointing to the value */
        const float q = -s, p = c;
        disc(x, y, r * 0.74f, H(0x1C110B)), disc(x - 0.5f, y - 0.6f, r * 0.66f, H(0x3A2616));
        for (int i = 1; i >= 0; i--) {                     /* its dark edge, then itself */
            const float o = (float)i * 1.3f, t = r * 1.12f + o, b = r * 0.78f + o, wt = 1.3f + o, wb = r * 0.40f + o;
            quad((float[]){x + c * t - q * wt, y + s * t - p * wt, x + c * t + q * wt, y + s * t + p * wt,
                           x - c * b + q * wb, y - s * b + p * wb, x - c * b - q * wb, y - s * b - p * wb}, i ? H(0x3A2616) : H(0x2A1A12));
        }
        line(x + c * r * 0.35f, y + s * r * 0.35f, x + c * r * 1.02f, y + s * r * 1.02f, 2.0f, H(0xFFF6E0));
        disc(x, y, r * 0.30f, H(0x5B4028)), disc(x - 0.7f, y - 0.9f, r * 0.16f, H(0x9A7850));
        break;
    }
    case K_LAB:                                            /* a clear skirt with a red hairline, fluted bakelite above */
        disc(x, y, r, H(0x2C332F)), disc(x, y, r * 0.95f, H(0xD9DDD2));
        for (int i = 0; i <= 20; i++) {
            float b = a - 0.375f + (float)i * 0.0375f - 0.375f;
            float in = i % 5 ? 0.84f : 0.76f;
            line(x + cosr(b) * r * in, y + sinr(b) * r * in, x + cosr(b) * r * 0.92f, y + sinr(b) * r * 0.92f, 1.0f, H(0x22282A));
        }
        for (int i = 0; i < 9; i++)
            disc(x + cosr(a + (float)i / 9.0f) * r * 0.52f, y + sinr(a + (float)i / 9.0f) * r * 0.52f, r * 0.16f, H(0x111213));
        disc(x, y, r * 0.55f, H(0x161718)), disc(x - 1.0f, y - 1.2f, r * 0.40f, H(0x3A3C3E)), disc(x, y, r * 0.36f, H(0x1C1D1F));
        line(x + c * r * 0.2f, y + s * r * 0.2f, x + c * r * 0.97f, y + s * r * 0.97f, 1.8f, H(0xE23B2E));
        break;
    case K_RADIO:                                          /* cream, a brass centre */
        disc(x, y, r, H(0x7A5B34)), disc(x, y, r * 0.95f, H(0xD9C8A0)), disc(x - 0.6f, y - 1.0f, r * 0.86f, H(0xF6EBCF));
        ring(x, y, r * 0.62f, 1.4f, H(0xB79C68));
        turned(x, y, r * 0.52f, 0x7E5A20, 0xFFE29A);
        disc(x + c * r * 0.78f, y + s * r * 0.78f, r * 0.12f, H(0x7A1E22));
        break;
    default:                                               /* a big black pedal knob with a white line right across the top */
        disc(x, y, r, H(0x0A0A0B));
        for (int i = 0; i < 10; i++)
            disc(x + cosr(a + (float)i / 10.0f) * r * 0.92f, y + sinr(a + (float)i / 10.0f) * r * 0.92f, r * 0.13f, H(0x0A0A0B));
        disc(x, y, r * 0.80f, H(0x26262A)), disc(x - r * 0.12f, y - r * 0.18f, r * 0.60f, H(0x3B3B41)), disc(x, y, r * 0.62f, H(0x202024));
        line(x, y, x + c * r * 0.98f, y + s * r * 0.98f, 3.0f, H(0xFFF6E4));
    }
}

/* ---- lettering: strokes on a grid 4 wide and 6 high. '~' before a stroke rounds its corners ---- */
static const char *glyph(char ch)
{
    switch (ch) {
    case 'A': return "06 20 46|14 34";
    case 'C': return "~41 40 00 06 46 45";
    case 'E': return "40 00 06 46|03 33";
    case 'F': return "40 00 06|03 33";
    case 'G': return "~41 40 00 06 46 43|43 23";
    case 'H': return "00 06|40 46|03 43";
    case 'I': return "00 06";
    case 'K': return "00 06|40 03 46";
    case 'L': return "00 06 46";
    case 'M': return "06 00 24 40 46";
    case 'N': return "06 00 46 40";
    case 'O': return "~20 40 46 06 00 20";
    case 'P': return "06 00|~00 40 43 03";
    case 'Q': return "~20 40 46 06 00 20|24 46";
    case 'R': return "06 00|~00 40 43 03|23 46";
    case 'S': return "~41 40 00 03 43 46 06 05";
    case 'T': return "00 40|20 26";
    case 'U': return "~00 06 46 40";
    default: return "00 16 21 36 40";                      /* W */
    }
}
typedef struct { float h, w, gap, weight, slant, round; } type_t;
static float letters(const char *s, float x, float y, const type_t *k, uint16_t c, int draw)     /* the width */
{
    const float x0 = x, ux = k->w * 0.25f, uy = k->h / 6.0f;
    for (; *s; s++) {
        const char *g = glyph(*s);
        while (draw && *g) {
            float p[10][2], lx, ly;
            int n = 0, rd = *g == '~';
            for (g += rd; *g && *g != '|'; g += *g == ' ') {
                p[n][1] = (float)(g[1] - '0') * uy;
                p[n][0] = x + (float)(g[0] - '0') * ux + (k->h - p[n][1]) * k->slant;
                p[n++][1] += y;
                g += 2;
            }
            g += *g == '|';
            lx = p[0][0], ly = p[0][1];
            for (int i = 1; i < n; i++) {
                float r = rd && i < n - 1 ? k->round : 0.0f;
                float ax = p[i][0] + (p[i - 1][0] - p[i][0]) * r, ay = p[i][1] + (p[i - 1][1] - p[i][1]) * r;
                line(lx, ly, ax, ay, k->weight, c);
                lx = ax, ly = ay;
                if (r > 0.0f) {
                    float bx = p[i][0] + (p[i + 1][0] - p[i][0]) * r, by = p[i][1] + (p[i + 1][1] - p[i][1]) * r;
                    for (int m = 1; m <= 5; m++) {
                        float t = (float)m * 0.2f, u = 1.0f - t;
                        float nx = ax * u * u + p[i][0] * 2.0f * u * t + bx * t * t, ny = ay * u * u + p[i][1] * 2.0f * u * t + by * t * t;
                        line(lx, ly, nx, ny, k->weight, c);
                        lx = nx, ly = ny;
                    }
                }
            }
        }
        x += (*s == 'I' ? 0.0f : k->w) + k->gap;
    }
    return x - k->gap - x0;
}
/* a signature: joined-up letters, a curve through points in tenths ('/' lifts the pen) */
static const char *hand(char ch, float *adv)
{
    switch (ch) {
    case 'T': *adv = 7.5f; return "-2-8 0-10 4-9 9-11/5-10 4-5 2-1 0 0 -2-1";
    case 'C': *adv = 8.0f; return "8-8 7-10 4-10 1-6 1-2 4 0 8-2";
    case 'w': *adv = 7.0f; return "-1-2 1-5 1-1 3-1 4-4 4-1 6-1 6-5 7-4";
    case 'a': *adv = 5.5f; return "4-4 2-5 0-2 1 0 3-2 4-5 4-1 6-1";
    case 'n': *adv = 6.0f; return "-1-1 1-5 1 0/1-2 3-5 4-4 4-1 6-1";
    case 'g': *adv = 5.5f; return "4-4 2-5 0-2 1 0 3-2 4-5 4 1 2 4 0 3 3 0 6-2";
    case 'e': *adv = 4.6f; return "-1-1 2-2 3-4 2-5 0-3 1 0 3 0 5-2";
    case 'o': *adv = 5.2f; return "3-5 1-5 0-2 1 0 3-1 4-3 3-5 4-4 6-4";
    default: *adv = 4.6f; return "-1-1 1-5 1-4 3-4 2-1 3 0 5-1";      /* r */
    }
}
static int num(const char **p)
{
    int s = 1, v = 0;
    if (**p == '-')
        s = -1, ++*p;
    while (**p >= '0' && **p <= '9')
        v = v * 10 + *(*p)++ - '0';
    return v * s;
}
static void signature(const char *s, float x, float y, float u, float w, uint16_t c)
{
    for (; *s; s++) {
        float adv, p[12][2];
        const char *g = hand(*s, &adv);
        while (*g) {
            int n = 0;
            while (*g && *g != '/') {
                float a = (float)num(&g);
                while (*g == ' ') g++;
                float b = (float)num(&g);
                while (*g == ' ') g++;
                p[n][0] = x + (a - b * 0.32f) * u, p[n++][1] = y + b * u;
            }
            g += *g == '/';
            for (int i = 0; i + 1 < n; i++) {
                const float *a = p[i ? i - 1 : 0], *b = p[i], *d = p[i + 1], *e = p[i + 2 < n ? i + 2 : n - 1];
                float lx = b[0], ly = b[1];
                for (int m = 1; m <= 6; m++) {
                    float t = (float)m / 6.0f, q[2];
                    for (int z = 0; z < 2; z++)
                        q[z] = 0.5f * (2.0f * b[z] + (d[z] - a[z]) * t + (2.0f * a[z] - 5.0f * b[z] + 4.0f * d[z] - e[z]) * t * t +
                                       (3.0f * b[z] - a[z] - 3.0f * d[z] + e[z]) * t * t * t);
                    line(lx, ly, q[0], q[1], w, c);
                    lx = q[0], ly = q[1];
                }
            }
        }
        x += adv * u;
    }
}
/* ---- readings ---- */
static void reading(const face_t *q, int x, int y, int w, uint16_t c, uint16_t dim)     /* the preset, or a message */
{
    if (q->msg) {
        centre(x + w / 2, y, q->msg, c);
        return;
    }
    text(x, y, q->preset, c, 0);
    text(x + w - len(q->count) * 6, y, q->count, dim, 0);
}
static void labels(const face_t *q, int k, int x, int yl, int yv, uint16_t c, uint16_t v, uint16_t hot)
{
    centre(x, yl, q->label[k], c);
    centre(x, yv, q->value[k], q->hot[k] ? hot : v);
}
static void plug(float x, float y, uint32_t c)             /* a hole with nothing in it on this page */
{
    glaze(0.35f), disc(x, y, 6.5f, BLK_), glaze(1.0f);
    disc(x, y - 0.5f, 5.0f, H(c));
}
static void pager(const face_t *q, float x, float y, float dx, uint32_t c)
{
    for (int i = 0; i < q->rows; i++)
        lamp(x + dx * (float)i, y, 2.2f, c, i == q->row ? 1.0f : 0.0f);
}

/* ================================================================ the ten === */
static const int X4[4] = {31, 90, 150, 209};

static void thumper_plate(void)                            /* an eighties drum box: warm grey plastic, coloured pads */
{
    static const type_t K = {21.0f, 16.5f, 6.5f, 5.6f, 0.0f, 0.36f};
    sheet(0, 0, 240, 240, 0xE3DBCB, 0xC9C0AE, M_PLASTIC);
    sheet(0, 0, 240, 42, 0x323136, 0x252428, M_PLASTIC);
    rect(0, 42, 240, 1, H(0x0E0E10)), rect(0, 43, 240, 1, H(0xF6F0E3));
    letters("THUMPER", 12.0f, 10.5f, &K, H(0xFF7A2E), 1);
    rect(186, 9, 1, 24, H(0x4A494F));
    window(120.0f, 59.0f, 220.0f, 17.0f, 2.0f, 0x1C0505);
    rect(0, 150, 240, 1, H(0xA79E8C)), rect(0, 151, 240, 1, H(0xF1EADB));
    for (int k = 0; k < 4; k++)
        ticks((float)X4[k], 95.0f, 19.5f, 22.5f, 11, 1.0f, H(0x3A3833));
}
static void thumper(const face_t *q)
{
    static const uint32_t PAD[11] = {0xE0412F, 0xE0412F, 0xE0412F, 0xF0832B, 0xF0832B, 0xF0832B, 0xF3C43C, 0xF3C43C, 0xF3C43C, 0xF4EFE2, 0xF4EFE2};
    pager(q, 198.0f, 29.0f, 10.0f, 0xFF4433);
    centre(213, 10, q->title, H(0xD8D2C4));
    reading(q, 16, 53, 208, H(0xFF4A3A), H(0xA32A22));
    for (int k = 0; k < 4; k++) {
        if (!q->has[k]) { plug((float)X4[k], 95.0f, 0xB3AA98); continue; }
        knob(K_DRUMBOX, (float)X4[k], 95.0f, 16.5f, q->f[k]);
        labels(q, k, X4[k], 120, 133, H(0x4A463D), H(0x141416), H(0xC2410C));
    }
    for (int i = 0; i < 11; i++) {
        const float x = 15.0f + (float)i * 21.0f, on = i == q->last ? q->hit : 0.0f, dn = on * 2.0f;
        const uint16_t c = H(PAD[i]);
        lamp(x, 163.0f, 2.2f, 0xFF3322, i == q->last ? 0.45f + on * 0.55f : 0.0f);
        slab(x, 202.0f, 18.5f, 60.0f, 3.0f, H(0x6B6456));
        slab(x, 201.0f + dn, 16.5f, 57.0f, 2.5f, mix(c, BLK_, 0.35f));
        slab(x, 199.5f + dn, 16.5f, 54.0f, 2.5f, mix(c, WHITE, on * 0.6f));
        glaze(0.45f), slab(x, 175.5f + dn, 14.0f, 2.0f, 1.0f, WHITE), glaze(0.14f), slab(x, 212.0f + dn, 16.5f, 28.0f, 2.5f, BLK_), glaze(1.0f);
    }
}

static void squelcher_plate(void)                          /* the silver bass box */
{
    static const type_t K = {17.0f, 13.0f, 5.5f, 3.6f, 0.30f, 0.42f};
    sheet(0, 0, 240, 240, 0xD3D6D8, 0xA6AAAD, M_BRUSHED);
    for (int i = 0; i < 2; i++)
        slab(120.0f, 120.0f, 232.0f - (float)i * 3.0f, 232.0f - (float)i * 3.0f, 6.0f, i ? H(0xC6C9CB) : H(0x1A1A1C));
    sheet(7, 7, 226, 226, 0xD3D6D8, 0xAEB2B5, M_BRUSHED);
    letters("SQUELCHER", 14.0f, 14.0f, &K, H(0x17181A), 1);
    rect(8, 38, 224, 2, H(0x17181A)), rect(8, 42, 224, 1, H(0x17181A));
    for (int k = 0; k < 4; k++) {
        ticks((float)X4[k] + (k == 0 ? 3.0f : k == 3 ? -3.0f : 0.0f), 79.0f, 16.5f, 19.5f, 11, 1.0f, H(0x17181A));
        if (k)
            rect(k * 60, 47, 1, 66, H(0x83878A));
    }
    rect(8, 117, 224, 1, H(0x17181A));
    window(120.0f, 130.0f, 214.0f, 15.0f, 2.0f, 0x061208);
    rect(8, 143, 224, 1, H(0x17181A));
}
static void squelcher(const face_t *q)
{
    static const int8_t WH[10] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16}, BL[10] = {1, 3, -1, 6, 8, 10, -1, 13, 15, -1};
    const int note = q->last % 12;
    centre(207, 11, q->title, H(0x17181A));
    pager(q, 207.0f - (float)(q->rows - 1) * 4.5f, 30.0f, 9.0f, 0xFF3322);
    reading(q, 17, 124, 206, H(0x6CF58A), H(0x2E8E46));
    for (int k = 0; k < 4; k++) {
        const int x = X4[k] + (k == 0 ? 3 : k == 3 ? -3 : 0);
        if (!q->has[k]) { plug((float)x, 79.0f, 0xB9BDC0); continue; }
        knob(K_SILVER, (float)x, 79.0f, 14.0f, q->f[k]);
        labels(q, k, x, 46, 101, H(0x3A3D40), H(0x101012), H(0xB4231A));
    }
    for (int i = 0; i < 10; i++) {                         /* the note played lights its key's lamp */
        const float x = 21.0f + (float)i * 22.0f, on = WH[i] % 12 == note && (WH[i] >= 12) == (q->last / 12 & 1) ? q->hit : 0.0f;
        slab(x, 206.5f, 20.0f, 48.0f, 2.0f, H(0x4A4D50));
        slab(x, 205.5f + on, 18.0f, 45.0f, 1.5f, H(0xF3F3EF)), slab(x, 224.0f + on, 18.0f, 8.0f, 1.5f, H(0xCFCFCA));
        lamp(x, 190.0f, 2.2f, 0xFF3322, on);
    }
    for (int i = 0; i < 10; i++)
        if (BL[i] > 0) {
            const float x = 32.0f + (float)i * 22.0f, on = BL[i] % 12 == note && (BL[i] >= 12) == (q->last / 12 & 1) ? q->hit : 0.0f;
            lamp(x, 151.5f, 2.0f, 0xFF3322, on);
            slab(x, 167.5f, 14.0f, 22.0f, 2.0f, H(0x0C0C0E)), slab(x, 166.0f + on, 11.0f, 17.0f, 1.5f, H(0x2C2C30));
        }
}

static void tinkler_plate(void)                            /* the first digital keyboards: membrane switches, sliders, an LCD */
{
    static const type_t K = {11.0f, 14.0f, 8.0f, 2.2f, 0.0f, 0.5f};
    sheet(0, 0, 240, 240, 0x2B2422, 0x1B1615, M_PLASTIC);
    letters("TINKLER", 13.0f, 11.0f, &K, H(0xF1E9DD), 1);
    rect(0, 30, 240, 3, H(0x1FA79A)), rect(0, 34, 240, 1, H(0x9B6BC9));
    slab(120.0f, 59.0f, 222.0f, 42.0f, 4.0f, H(0x0C0A0A));
    sheet(15, 43, 210, 32, 0x9DBE6E, 0x86A85B, M_PLAIN);
    glaze(0.25f), rect(15, 43, 210, 1, BLK_), glaze(1.0f);
    for (int k = 0; k < 4; k++) {
        const float x = (float)X4[k];
        slab(x, 127.0f, 34.0f, 78.0f, 4.0f, H(0x15110F));
        for (int i = 0; i <= 10; i++)
            rect(X4[k] - 13, 94 + i * 66 / 10, i % 5 ? 4 : 7, 1, H(0x8C8178)), rect(X4[k] + (i % 5 ? 9 : 6), 94 + i * 66 / 10, i % 5 ? 4 : 7, 1, H(0x8C8178));
        slab(x, 127.0f, 4.0f, 70.0f, 2.0f, BLK_);
    }
}
static void tinkler(const face_t *q)
{
    const uint16_t ink = H(0x1E2C14);
    if (q->msg)
        centre(120, 53, q->msg, ink);
    else {
        text(19, 44, q->preset, ink, 1);
        text(221 - len(q->count) * 6, 46, q->count, ink, 0);
        text(19, 61, q->title, ink, 0);
        for (int i = 0; i < 26; i++) {                     /* a level meter in the glass */
            int on = (float)i < q->hit * 26.0f;
            rect(142 + i * 3, on ? 63 : 69, 2, on ? 8 : 2, ink);
        }
    }
    for (int k = 0; k < 4; k++) {
        const float x = (float)X4[k], y = 160.0f - q->f[k] * 66.0f;
        if (!q->has[k])
            continue;
        soft(x, y + 3.0f, 22.0f, 12.0f, 2.0f, 6.0f, 0.6f);
        slab(x, y, 24.0f, 14.0f, 2.0f, H(0x0E0C0C)), slab(x, y - 0.5f, 22.0f, 11.0f, 1.5f, H(0x4A4340));
        slab(x, y - 4.0f, 22.0f, 3.0f, 1.0f, H(0x6B625D)), rect((int)x - 11, (int)y - 1, 22, 2, H(0xF6F0E6));
        labels(q, k, X4[k], 169, 181, H(0xA79B90), H(0xF1E9DD), H(0x3FE0CF));
    }
    for (int i = 0; i < 6; i++) {
        const float x = 25.0f + (float)i * 38.0f;
        const int is = i < q->rows, on = i == q->row;
        const uint32_t c = i < 4 ? 0x1FA79A : 0x9B6BC9;
        slab(x, 216.0f, 34.0f, 28.0f, 3.0f, H(0x0E0B0B));
        slab(x, 216.0f, 32.0f, 26.0f, 2.5f, is ? mix(H(c), on ? WHITE : BLK_, on ? 0.25f : 0.35f) : H(0x3A322F));
        glaze(0.2f), rect((int)x - 14, 205, 28, 1, WHITE), glaze(1.0f);
        lamp(x, 211.0f, 2.2f, 0xFF3322, on ? 1.0f : 0.0f);
        rect((int)x - 9, 221, 18, 1, H(0x0E0B0B));
    }
}

static void stacker_plate(void)                            /* the big seventies polysynth: walnut, black steel, white print */
{
    static const type_t K = {16.0f, 14.0f, 6.0f, 3.0f, 0.0f, 0.5f};
    sheet(0, 0, 240, 240, 0x1D1E21, 0x121315, M_PLASTIC);
    sheet(0, 0, 13, 240, 0x8E5530, 0x6E3E20, M_WOOD_UP), sheet(227, 0, 13, 240, 0x8E5530, 0x6E3E20, M_WOOD_UP);
    rect(13, 0, 1, 240, BLK_), rect(226, 0, 1, 240, BLK_), rect(12, 0, 1, 240, H(0xB67C50)), rect(227, 0, 1, 240, H(0xB67C50));
    letters("STACKER", 22.0f, 12.0f, &K, H(0xF4F1EA), 1);
    rect(14, 36, 212, 2, H(0xE24B35)), rect(14, 39, 212, 2, H(0xF09A36)), rect(14, 42, 212, 2, H(0x4FA3D8));
    window(120.0f, 59.0f, 196.0f, 16.0f, 2.0f, 0x1A0E02);
    slab(120.0f, 125.0f, 206.0f, 108.0f, 5.0f, H(0xD8D4CA)), slab(120.0f, 125.0f, 204.0f, 106.0f, 4.0f, H(0x17181A));
    screw(20.0f, 232.0f, 3.2f, 0.1f), screw(220.0f, 232.0f, 3.2f, 0.32f);
}
static void stacker(const face_t *q)
{
    static const uint32_t TAB[6] = {0xE9E4D6, 0xE24B35, 0xF09A36, 0xF3C93F, 0x5DB37A, 0x4FA3D8};
    static const int X[4] = {42, 94, 146, 198};
    reading(q, 26, 53, 188, H(0xFFB23E), H(0x9A6417));
    rect(120 - len(q->title) * 3 - 5, 66, len(q->title) * 6 + 10, 12, H(0x17181A));
    centre(120, 67, q->title, H(0xF4F1EA));
    for (int k = 0; k < 4; k++) {
        const float x = (float)X[k];
        if (!q->has[k]) { plug(x, 111.0f, 0x303136); continue; }
        ticks(x, 111.0f, 21.5f, 24.0f, 11, 1.0f, H(0xD8D4CA));
        knob(K_MOOG, x, 111.0f, 19.0f, q->f[k]);
        labels(q, k, X[k], 140, 154, H(0xB4B0A6), H(0xF4F1EA), H(0xFFB23E));
    }
    for (int i = 0; i < 6; i++) {                          /* rocker tabs: the page of knobs */
        const float x = 38.0f + (float)i * 33.0f;
        const int on = i == q->row, is = i < q->rows;
        const uint16_t c = is ? H(TAB[i]) : H(0x34353A);
        lamp(x, 189.0f, 2.2f, 0xFF3322, on ? 1.0f : 0.0f);
        slab(x, 213.0f, 27.0f, 34.0f, 3.0f, BLK_);
        slab(x, 213.0f, 24.0f, 31.0f, 2.0f, mix(c, BLK_, on ? 0.12f : 0.3f));
        slab(x, on ? 206.0f : 220.0f, 24.0f, 16.0f, 2.0f, mix(c, BLK_, on ? 0.35f : 0.0f));
        glaze(0.4f), rect((int)x - 10, on ? 214 : 213, 20, 1, WHITE), glaze(1.0f);
    }
}

static void sweeper_plate(void)                            /* the blue wavetable machine, with a scope */
{
    static const type_t K = {9.0f, 17.0f, 9.5f, 1.8f, 0.0f, 0.5f};
    sheet(0, 0, 240, 240, 0x2D4494, 0x16235C, M_PLASTIC);
    letters("SWEEPER", 16.0f, 10.0f, &K, H(0xDCE9FF), 1);
    glaze(0.4f), slab(120.0f, 81.0f, 220.0f, 102.0f, 12.0f, H(0x7C98E8)), glaze(1.0f);
    slab(120.0f, 80.0f, 220.0f, 102.0f, 12.0f, H(0x0A0F26)), slab(120.0f, 80.0f, 212.0f, 94.0f, 9.0f, H(0x03121A));
    for (int i = 1; i < 10; i++)
        rect(14 + i * 21, 34, 1, 92, H(0x0A2A34));
    for (int i = 1; i < 5; i++)
        rect(15, 33 + i * 19, 210, 1, H(0x0A2A34));
    rect(10, 139, 220, 1, H(0x7C98E8));
    for (int k = 0; k < 4; k++)
        ticks((float)X4[k], 166.0f, 19.0f, 22.0f, 11, 1.0f, H(0xA9C1F8));
}
static void sweeper(const face_t *q)
{
    const float scan = q->main[1], bend = q->main[2], rip = q->main[3];
    clip(16, 34, 224, 127);
    for (int j = 7; j >= 0; j--) {                         /* a table's waves, one behind another; the one that plays is bright */
        const float z = (float)j / 7.0f, near = 1.0f - z, d = z - scan, lit = clamp01(1.0f - d * d * 30.0f);
        const float x0 = 28.0f + z * 38.0f, w = 158.0f - z * 14.0f, y0 = 106.0f - z * 38.0f, amp = 18.0f + q->hit * 7.0f;
        const uint16_t c = mix(mix(H(0x03121A), H(0x2BB6C9), 0.25f + near * 0.35f), H(0xB9FFF4), lit);
        float lx = 0.0f, ly = 0.0f;
        for (int i = 0; i <= 36; i++) {
            const float p = (float)i / 36.0f, u = p + bend * 0.12f * sound_sin(p);
            float v = sound_sin(u) * (1.0f - z * 0.6f) + sound_sin(u * 3.0f) * z * 0.55f + sound_sin(u * 5.0f + 0.2f) * z * z * 0.45f;
            v += sound_sin(u * 11.0f + (float)(q->t % 1000) * 0.001f) * rip * 0.35f;
            const float x = x0 + p * w, y = y0 - v * amp * (0.55f + lit * 0.45f);
            if (i)
                line(lx, ly, x, y, 1.0f + lit * 1.1f, c);
            lx = x, ly = y;
        }
    }
    clip(0, 0, SCR, SCR);
    reading(q, 20, 34, 200, H(0xB9FFF4), H(0x2BB6C9));
    glaze(0.05f), quad((float[]){20.0f, 34.0f, 90.0f, 34.0f, 40.0f, 126.0f, 20.0f, 126.0f}, WHITE), glaze(1.0f);
    for (int k = 0; k < 4; k++) {
        if (!q->has[k]) { plug((float)X4[k], 166.0f, 0x2A3C86); continue; }
        knob(K_BLUE, (float)X4[k], 166.0f, 16.0f, q->f[k]);
        labels(q, k, X4[k], 190, 203, H(0xA9C1F8), WHITE, H(0x7CF4E4));
    }
    text(16, 222, q->title, H(0xDCE9FF), 0);
    pager(q, 224.0f - (float)(q->rows - 1) * 11.0f, 228.0f, 11.0f, 0x55E8FF);
}

static void swirler_plate(void)                            /* the organ and its cabinet: walnut, louvres, drawbars */
{
    static const type_t K = {13.0f, 12.0f, 5.0f, 2.8f, 0.18f, 0.5f};
    sheet(0, 0, 240, 240, 0x8A4F2B, 0x5E3119, M_WOOD);
    soft(74.0f, 26.0f, 126.0f, 24.0f, 5.0f, 8.0f, 0.6f);
    slab(74.0f, 24.0f, 130.0f, 28.0f, 5.0f, H(0x5B4A2A)), slab(74.0f, 23.5f, 128.0f, 26.0f, 4.0f, H(0xE9CF8F)), slab(74.0f, 24.0f, 124.0f, 22.0f, 3.0f, H(0x2A1610));
    letters("SWIRLER", 17.0f, 17.5f, &K, H(0xF6DE9F), 1);
    window(74.0f, 56.0f, 126.0f, 17.0f, 2.0f, 0xF2E8CF);
    soft(192.0f, 52.0f, 78.0f, 84.0f, 6.0f, 6.0f, 0.5f);
    slab(192.0f, 51.0f, 80.0f, 88.0f, 7.0f, H(0x3A1E10)), slab(192.0f, 51.0f, 74.0f, 82.0f, 5.0f, H(0x0C0705));
    soft(120.0f, 151.0f, 226.0f, 82.0f, 5.0f, 5.0f, 0.5f);
    slab(120.0f, 151.0f, 228.0f, 84.0f, 5.0f, H(0x1A0F0A));
    sheet(8, 111, 224, 80, 0x2C1A12, 0x1C100B, M_PLASTIC);
    rect(8, 111, 224, 1, H(0x070404));
}
static void swirler(const face_t *q)
{
    static const uint32_t CAP[4] = {0x7A3B22, 0xF4ECDA, 0xF4ECDA, 0x1C1C1F};
    static float turn;
    if (gfx_first && !q->idle)
        turn += 0.004f + q->main[3] * 0.035f;
    turn -= turn >= 1.0f ? 1.0f : 0.0f;
    if (q->msg)
        clip(8, 64 - 20, 146, 70), centre(74, 50, q->msg, H(0x2A1610)), clip(0, 0, SCR, SCR);
    else {
        text(16, 50, q->preset, H(0x2A1610), 0);
        text(134 - len(q->count) * 6, 50, q->count, H(0x8A6A48), 0);
    }
    text(14, 76, q->title, H(0xF2DDB6), 0);
    pager(q, 17.0f, 96.0f, 11.0f, 0xFFB23E);
    /* the horn turning behind the louvres */
    {
        const float c = cosr(turn), s = sinr(turn), x = 192.0f, y = 51.0f, w = 5.0f + (s + 1.0f) * 4.5f;
        glaze(0.10f + q->hit * 0.16f), disc(x, y, 36.0f, H(0xFF9A3C)), disc(x, y, 25.0f, H(0xFF9A3C)), glaze(1.0f);
        line(x - c * 26.0f, y, x + c * 26.0f, y, 7.0f, H(0x6E6256));
        oval(x + c * 26.0f, y, 3.0f + (c < 0.0f ? -c : c) * 3.0f, 9.0f + w, H(0xB7A58C)), oval(x + c * 27.0f, y, 2.0f + (c < 0.0f ? -c : c) * 2.0f, 6.0f + w, H(0x1A120C));
        oval(x - c * 26.0f, y, 3.0f + (c < 0.0f ? -c : c) * 2.0f, 22.0f - w, H(0x9A8A74));
        slab(x, y, 11.0f, 20.0f, 3.0f, H(0x8E8070));
        for (int i = 0; i < 6; i++) {
            const int yy = 14 + i * 14;
            rect(155, yy, 74, 7, H(0x6A3A1E)), rect(155, yy, 74, 1, H(0xA86B3E)), rect(155, yy + 6, 74, 1, H(0x2C160B));
        }
    }
    for (int k = 0; k < 4; k++) {                          /* pulled out towards you: further is more */
        const float x = (float)X4[k], y = 122.0f + q->f[k] * 53.0f;
        if (!q->has[k])
            continue;
        const uint32_t c = CAP[k];
        rect(X4[k] - 8, 112, 16, (int)y - 112, H(0xDCD6C8)), rect(X4[k] - 8, 112, 2, (int)y - 112, H(0xFFFDF4)), rect(X4[k] + 6, 112, 2, (int)y - 112, H(0x99917F));
        for (int i = 0; i < 9 && 114 + i * 7 < (int)y - 9; i++)
            rect(X4[k] - 4, 114 + i * 7, 8, 1, H(0x4A443A));
        soft(x, y + 5.0f, 30.0f, 16.0f, 4.0f, 7.0f, 0.7f);
        slab(x, y, 36.0f, 19.0f, 5.0f, mix(H(c), BLK_, 0.45f)), slab(x, y - 1.0f, 35.0f, 16.0f, 4.5f, H(c));
        glaze(0.4f), slab(x, y - 6.0f, 28.0f, 2.5f, 1.2f, WHITE), glaze(1.0f);
        labels(q, k, X4[k], 199, 213, H(0xF2DDB6), WHITE, H(0xFFC861));
    }
}

static void twanger_plate(void)                            /* a tweed amplifier */
{
    sheet(0, 0, 240, 240, 0xD9AE62, 0xC6954A, M_TWEED);
    soft(120.0f, 52.0f, 226.0f, 88.0f, 4.0f, 6.0f, 0.5f);
    slab(120.0f, 51.0f, 228.0f, 90.0f, 4.0f, H(0x8E8E92));
    sheet(8, 8, 224, 86, 0xF4F5F6, 0xB4B7BB, M_BRUSHED);
    screw(14.0f, 14.0f, 3.0f, 0.12f), screw(226.0f, 14.0f, 3.0f, 0.3f), screw(14.0f, 88.0f, 3.0f, 0.4f), screw(226.0f, 88.0f, 3.0f, 0.05f);
    slab(120.0f, 169.0f, 228.0f, 132.0f, 7.0f, H(0x3A2412));
    sheet(10, 107, 220, 124, 0x6B3A2C, 0x4F281F, M_CLOTH);
    glaze(0.3f), rect(10, 107, 220, 3, BLK_), glaze(1.0f);
    soft(120.0f, 122.0f, 208.0f, 18.0f, 2.0f, 5.0f, 0.5f);
    slab(120.0f, 121.0f, 208.0f, 19.0f, 2.0f, H(0x6E5424)), slab(120.0f, 120.5f, 206.0f, 17.0f, 1.5f, H(0xE8C878));
}
static void twanger(const face_t *q)
{
    static const int X[4] = {38, 93, 147, 202};
    if (!q->msg)
        lamp(120.0f, 86.0f, 3.6f, 0xFF2A1E, 0.55f + q->hit * 0.45f);
    centre(68, 80, q->title, H(0x33302C));
    pager(q, 172.0f - (float)(q->rows - 1) * 4.5f, 86.0f, 9.0f, 0xFFB23E);
    for (int k = 0; k < 4; k++) {
        if (!q->has[k]) { plug((float)X[k], 31.0f, 0xC9CCD0); continue; }
        ticks((float)X[k], 31.0f, 17.0f, 19.0f, 11, 1.0f, H(0x33302C));
        knob(K_CHICKEN, (float)X[k], 31.0f, 14.5f, q->f[k]);
        labels(q, k, X[k], 51, 64, H(0x5A5650), H(0x141210), H(0xB4231A));
    }
    reading(q, 22, 115, 196, H(0x2A1A0C), H(0x86642C));
    {                                                      /* the speaker behind the cloth, moving */
        const float r = 41.0f + q->hit * 2.0f;
        clip(10, 133, 230, 231);
        glaze(0.28f), disc(120.0f, 183.0f, 47.0f, BLK_), glaze(0.22f), ring(120.0f, 183.0f, r, 4.0f, H(0xE0B07A)), ring(120.0f, 183.0f, r * 0.7f, 1.5f, BLK_);
        glaze(0.35f), disc(120.0f, 183.0f, 14.0f + q->hit * 3.0f, BLK_), glaze(1.0f);
        clip(0, 0, SCR, SCR);
    }
    glaze(0.6f), signature("Twanger", 50.0f, 199.0f, 3.1f, 4.6f, H(0x1A0C06)), glaze(1.0f);
    signature("Twanger", 48.5f, 197.0f, 3.1f, 3.2f, H(0xF8EFD8));
}

static void clanger_plate(void)                            /* bench test gear: hammered enamel, a meter, printed tape */
{
    static const type_t K = {12.0f, 9.5f, 4.6f, 2.2f, 0.0f, 0.5f};
    sheet(0, 0, 240, 240, 0x8EA39A, 0x70857D, M_HAMMER);
    screw(8.0f, 8.0f, 4.0f, 0.1f), screw(232.0f, 8.0f, 4.0f, 0.2f), screw(8.0f, 232.0f, 4.0f, 0.33f), screw(232.0f, 232.0f, 4.0f, 0.05f);
    glaze(0.45f), letters("CLANGER", 17.0f, 16.0f, &K, WHITE, 1), glaze(1.0f), letters("CLANGER", 17.0f, 15.0f, &K, H(0x18201D), 1);
    soft(178.0f, 50.0f, 104.0f, 74.0f, 6.0f, 6.0f, 0.5f);
    slab(178.0f, 48.0f, 106.0f, 76.0f, 7.0f, H(0x17191A)), slab(178.0f, 44.0f, 96.0f, 58.0f, 3.0f, H(0xF4EBCF));
    for (int i = 0; i <= 10; i++) {
        const float a = 0.625f + 0.25f * (float)i / 10.0f, n = i % 5 ? 45.0f : 48.0f;
        line(178.0f + cosr(a) * 41.0f, 73.0f + sinr(a) * 41.0f, 178.0f + cosr(a) * n, 73.0f + sinr(a) * n, i > 7 ? 2.0f : 1.2f, i > 7 ? H(0xC92E22) : H(0x22282A));
    }
    arc(178.0f, 73.0f, 41.0f, 41.0f, 0.625f, 0.80f, 1.2f, H(0x22282A)), arc(178.0f, 73.0f, 41.0f, 41.0f, 0.80f, 0.875f, 2.2f, H(0xC92E22));
    slab(120.0f, 192.0f, 216.0f, 1.0f, 0.5f, H(0x33403B));
}
static void clanger(const face_t *q)
{
    static float needle;
    const float to = 0.03f + q->hit * 0.85f;
    if (gfx_first && !q->idle)
        needle += (to - needle) * (to > needle ? 0.45f : 0.12f);
    {
        const float a = 0.625f + 0.25f * needle;
        glaze(0.2f), line(180.0f, 74.0f, 180.0f + cosr(a) * 45.0f, 75.0f + sinr(a) * 45.0f, 1.6f, BLK_), glaze(1.0f);
        line(178.0f, 73.0f, 178.0f + cosr(a) * 46.0f, 73.0f + sinr(a) * 46.0f, 1.5f, H(0x141618));
        slab(178.0f, 79.0f, 96.0f, 13.0f, 3.0f, H(0x17191A)), disc(178.0f, 77.0f, 5.0f, H(0x303436)), disc(177.4f, 76.2f, 2.5f, H(0x6B7174));
        glaze(0.12f), quad((float[]){134.0f, 16.0f, 176.0f, 16.0f, 150.0f, 71.0f, 132.0f, 71.0f}, WHITE), glaze(1.0f);
    }
    centre(178, 57, q->title, H(0x6B6350));
    {                                                      /* the sound, on punched tape */
        const char *s = q->msg ? q->msg : q->preset;
        const int w = len(s) * 6 + 12, x = q->msg ? 120 - w / 2 : 12, y = q->msg ? 93 : 41;
        glaze(0.4f), rect(x + 1, y + 2, w, 16, BLK_), glaze(1.0f);
        rect(x, y, w, 16, H(0xB3261E)), rect(x, y, w, 1, H(0xE2584C)), rect(x, y + 15, w, 1, H(0x77140E));
        text(x + 6, y + 2, s, H(0xFFF3EC), 0);
        rect(12, 63, len(q->count) * 6 + 12, 16, H(0x17191A)), rect(12, 63, len(q->count) * 6 + 12, 1, H(0x4A4E50));
        text(18, 65, q->count, H(0xE8ECEA), 0);
    }
    for (int k = 0; k < 4; k++) {
        const float x = (float)X4[k];
        if (!q->has[k]) { plug(x, 133.0f, 0x7E938A); continue; }
        glaze(0.8f), quad((float[]){x - 3.0f, 107.0f, x + 3.0f, 107.0f, x, 111.0f, x, 111.0f}, H(0xC92E22)), glaze(1.0f);
        knob(K_LAB, x, 133.0f, 21.0f, q->f[k]);
        labels(q, k, X4[k], 161, 175, H(0x22302B), H(0x0A100E), H(0x9C1710));
    }
    for (int i = 0; i < q->rows; i++) {                    /* a toggle for each page of knobs */
        const float x = 120.0f + ((float)i - (float)(q->rows - 1) * 0.5f) * 32.0f, up = i == q->row ? -8.0f : 8.0f;
        disc(x, 212.0f, 8.5f, H(0x33403B)), turned(x, 212.0f, 7.6f, 0x6E7478, 0xF0F2F3), disc(x, 212.0f, 4.0f, H(0x141618));
        line(x, 212.0f, x, 212.0f + up, 4.4f, H(0x8A8F93)), disc(x, 212.0f + up, 3.6f, H(0xE6E9EB)), disc(x - 0.8f, 211.0f + up, 1.4f, WHITE);
        lamp(x + 13.0f, 201.0f, 1.8f, 0xFFB23E, i == q->row ? 1.0f : 0.0f);
    }
}

static void crooner_plate(void)                            /* a valve radio: bakelite, brass and cream */
{
    sheet(0, 0, 240, 240, 0x7A2228, 0x471015, M_BAKELITE);
    glaze(0.22f), slab(120.0f, 3.0f, 236.0f, 4.0f, 2.0f, WHITE), glaze(1.0f);
    /* the arch */
    disc(120.0f, 104.0f, 98.0f, H(0x2A0709)), disc(120.0f, 104.0f, 96.0f, H(0xE2BE72)), disc(120.0f, 104.0f, 92.5f, H(0x8A6428));
    for (int j = 13 < qy0 ? qy0 : 13; j < 104 && j < qy1; j++)
        for (int i = 28 < qx0 ? qx0 : 28; i < 212 && i < qx1; i++) {
            const int dx = i - 120, dy = j - 104;
            if (dx * dx + dy * dy < 91 * 91)
                dot(i, j, 0x5C3A22, ((i >> 1) + (j >> 1)) & 1 ? 1.1f : 0.8f);
        }
    for (int i = -5; i <= 5; i++) {                        /* a fan of brass bars */
        const float x = (float)i * 16.0f, h = __builtin_sqrtf(91.0f * 91.0f - x * x);
        line(120.0f + x + 1.5f, 104.0f, 120.0f + x + 1.5f, 106.0f - h, 5.0f, H(0x24100A));
        line(120.0f + x, 104.0f, 120.0f + x, 106.0f - h, 5.0f, H(0x9C7430)), line(120.0f + x - 0.8f, 104.0f, 120.0f + x - 0.8f, 107.0f - h, 2.4f, H(0xF4D88F));
    }
    sheet(0, 104, 240, 136, 0x68191F, 0x471015, M_BAKELITE);
    slab(120.0f, 105.0f, 214.0f, 4.0f, 2.0f, H(0xE2BE72)), slab(120.0f, 106.5f, 214.0f, 1.0f, 0.5f, H(0x5C3E14));
    slab(120.0f, 126.0f, 220.0f, 30.0f, 6.0f, H(0x8A6428)), slab(120.0f, 125.5f, 218.0f, 28.0f, 5.0f, H(0xE2BE72)), slab(120.0f, 126.0f, 212.0f, 23.0f, 3.0f, H(0x2A1206));
}
static void crooner(const face_t *q)
{
    const float glow = 0.86f + q->hit * 0.16f;
    if (SEE(16, 116, 224, 137, gfx_sum(&glow, 4)))
        for (int j = qy0 > 116 ? qy0 - 116 : 0; j < 21 && 116 + j < qy1; j++)
          for (int i = qx0 > 16 ? qx0 - 16 : 0; i < 208 && 16 + i < qx1; i++) {   /* the dial, lit from its middle */
            const float dx = ((float)i - 104.0f) / 130.0f, dy = ((float)j - 10.0f) / 26.0f;
            dot(16 + i, 116 + j, 0xFFCB6B, (1.0f - (dx * dx + dy * dy) * 0.6f) * glow);
        }
    for (int i = 0; i <= 26; i++)
        rect(20 + i * 200 / 26, 131, 1, i % 2 ? 3 : 5, H(0x5A2A08));
    reading(q, 21, 118, 198, H(0x2A0E02), H(0x5E2C08));
    rect(17 + (int)(204.0f * (float)q->row / (float)(q->rows > 1 ? q->rows - 1 : 1)), 116, 2, 21, H(0xC4161C));   /* the pointer: which page */
    {                                                      /* the tuning eye: it closes as the note gets louder */
        const float open = 0.16f * (1.0f - q->hit * 0.95f);
        disc(120.0f, 82.0f, 18.5f, H(0x24100A)), disc(120.0f, 82.0f, 17.0f, H(0xE2BE72)), disc(120.0f, 82.0f, 14.5f, H(0x04140A));
        for (int j = SEE(105, 67, 136, 98, gfx_sum(&open, 4)) ? 67 : 98; j < 98; j++)
            for (int i = 105; i < 136; i++) {
                const float dx = (float)i + 0.5f - 120.0f, dy = (float)j + 0.5f - 82.0f, d = __builtin_sqrtf(dx * dx + dy * dy);
                if (d > 13.6f || d < 4.6f)
                    continue;
                const float ang = (dx < 0.0f ? -dx : dx) / d;                       /* a wedge of dark, at the bottom */
                const int dark = dy > 0.0f && ang < sound_sin(open);
                dot(i, j, dark ? 0x0B4A24 : 0x4CFF8E, 0.55f + d * 0.034f);
            }
        disc(120.0f, 82.0f, 4.6f, H(0x140A08));
    }
    glaze(0.7f), signature("Crooner", 65.0f, 54.0f, 3.0f, 6.0f, H(0x24100A)), glaze(1.0f);
    signature("Crooner", 64.0f, 52.5f, 3.0f, 3.4f, H(0xFFF3D2));
    centre(120, 143, q->title, H(0xE2BE72));
    for (int k = 0; k < 4; k++) {
        if (!q->has[k]) { plug((float)X4[k], 180.0f, 0x7A2228); continue; }
        ticks((float)X4[k], 180.0f, 21.0f, 23.5f, 9, 1.2f, H(0xE2BE72));
        knob(K_RADIO, (float)X4[k], 180.0f, 18.0f, q->f[k]);
        labels(q, k, X4[k], 207, 221, H(0xE2BE72), H(0xFFF3D2), H(0xFFD25E));
    }
}

static void fistful_plate(void)                            /* a stompbox, on the floor */
{
    static const type_t K = {21.0f, 14.0f, 7.0f, 5.0f, 0.0f, 0.5f};
    sheet(0, 0, 240, 240, 0x2A2724, 0x1A1816, M_CLOTH);
    for (int s = 0; s < 2; s++) {                          /* the plugs either side */
        const float x = s ? 231.0f : 9.0f;
        slab(x, 100.0f, 20.0f, 20.0f, 3.0f, H(0x5A5C60)), slab(x, 96.0f, 20.0f, 6.0f, 2.0f, H(0xC9CCD0));
    }
    soft(120.0f, 124.0f, 208.0f, 226.0f, 16.0f, 12.0f, 0.8f);
    slab(120.0f, 120.5f, 212.0f, 237.0f, 16.0f, H(0x7E1C10)), slab(120.0f, 118.0f, 212.0f, 232.0f, 16.0f, H(0xFF7A55));
    slab(120.0f, 119.5f, 211.0f, 232.0f, 15.5f, H(0xDE3B22));
    for (int j = 6 < qy0 ? qy0 : 6; j < 232 && j < qy1; j++)
        for (int i = 18 < qx0 ? qx0 : 18; i < 222 && i < qx1; i++) {
            const int in = (j > 16 && j < 222) || (i > 28 && i < 212);
            if (in)
                dot(i, j, blend(0xEE4D30, 0xCB2F19, (float)j / 236.0f), 0.98f + rnd(i, j) * 0.04f);
        }
    /* a band of tartan behind the title */
    for (int j = 156 < qy0 ? qy0 : 156; j < 194 && j < qy1; j++)
        for (int i = 14 < qx0 ? qx0 : 14; i < 226 && i < qx1; i++) {
            const int a = (i + 4) % 32, b = (j - 156 + 13) % 32, tw = (i + j) & 1;
            uint32_t c = 0x1D3A34;
            if (tw ? (a > 9 && a < 21) : (b > 9 && b < 21))
                c = 0x12222E;
            if (tw ? (a == 2 || a == 28) : (b == 2 || b == 28))
                c = 0xF2C14E;
            if (tw ? a == 15 : b == 15)
                c = 0xE8553A;
            dot(i, j, c, 1.0f);
        }
    rect(14, 155, 212, 1, H(0x7E1C10)), rect(14, 194, 212, 1, H(0xFF8A66));
    {
        const float w = letters("FISTFUL", 0.0f, 0.0f, &K, 0, 0);
        letters("FISTFUL", 121.5f - w * 0.5f, 166.5f, &K, H(0x0C1614), 1), letters("FISTFUL", 120.0f - w * 0.5f, 164.5f, &K, H(0xFFF1D6), 1);
    }
    window(120.0f, 143.0f, 190.0f, 15.0f, 2.0f, 0xFFF1D6);
    screw(25.0f, 13.0f, 3.4f, 0.1f), screw(215.0f, 13.0f, 3.4f, 0.27f), screw(25.0f, 226.0f, 3.4f, 0.4f), screw(215.0f, 226.0f, 3.4f, 0.02f);
}
static void fistful(const face_t *q)
{
    static const int X[4] = {52, 188, 52, 188}, Y[4] = {26, 26, 91, 91};
    for (int k = 0; k < 4; k++) {
        const float x = (float)X[k], y = (float)Y[k];
        if (!q->has[k]) { plug(x, y, 0xC23A24); continue; }
        ticks(x, y, 18.5f, 21.0f, 11, 1.3f, H(0xFFE2C0));
        knob(K_PEDAL, x, y, 16.0f, q->f[k]);
        labels(q, k, X[k], Y[k] + 17, Y[k] + 29, H(0xFFE2C0), WHITE, H(0xFFE75A));
    }
    centre(120, 15, q->title, WHITE);
    pager(q, 120.0f - (float)(q->rows - 1) * 4.5f, 34.0f, 9.0f, 0xFFF1A0);
    for (int i = 0; i < 4; i++) {                          /* a chord box: the four notes of the hand */
        rect(103, 55 + i * 13, 35, 1, H(0xFFE2C0)), rect(103 + i * 34 / 3, 55, 1, 40, H(0xFFE2C0));
        const int at = (q->last * 3 + i * 5 + (int)(q->main[0] * 17.0f) * (i + 1)) % 3;
        disc(103.5f + (float)(i * 34 / 3), 61.5f + (float)at * 13.0f, 4.0f + q->hit * 1.5f, mix(H(0x3A0E06), H(0xFFE75A), q->hit));
    }
    rect(102, 53, 37, 3, H(0xFFE2C0));
    lamp(120.0f, 113.0f, 4.0f, 0xFF2A1E, 0.35f + q->hit * 0.65f);
    reading(q, 29, 137, 182, H(0x3A0E06), H(0xA2583A));
    {                                                      /* the footswitch goes down with each chord */
        const float r = 13.0f - q->hit * 1.0f;
        soft(120.0f, 216.0f, 26.0f, 26.0f, 13.0f, 8.0f, 0.6f);
        for (int i = 0; i < 6; i++)
            disc(120.0f + cosr((float)i / 6.0f) * 12.0f, 214.0f + sinr((float)i / 6.0f) * 12.0f, 6.5f, H(0x7C8085));
        disc(120.0f, 214.0f, 15.0f, H(0xB4B8BC)), ring(120.0f, 214.0f, 14.0f, 1.0f, H(0x5A5E62));
        turned(120.0f, 214.0f, r, 0x787C80, 0xFFFFFF), ring(120.0f, 214.0f, r, 1.0f, H(0x4A4D50));
    }
}
typedef void plate_t(void);
typedef void live_t(const face_t *q);
void face(const face_t *q)
{
    static plate_t *const P[NTYPE] = {thumper_plate, squelcher_plate, tinkler_plate, stacker_plate, sweeper_plate,
                                      swirler_plate, twanger_plate, clanger_plate, crooner_plate, fistful_plate};
    static live_t *const L[NTYPE] = {thumper, squelcher, tinkler, stacker, sweeper, swirler, twanger, clanger, crooner, fistful};
    pen(0.0f, 0.0f, 1.0f);
    if (SEE(0, 0, SCR, SCR, 0x9A00u + (uint32_t)q->type)) {
        gfx_quiet++;
        P[q->type]();
        gfx_quiet--;
    }
    L[q->type](q);
}

/* ================================================================ the shelf of songs === */
static const uint32_t TAPE[10] = {0xE8553A, 0xF09A36, 0xF2C14E, 0x5DB37A, 0x1FA79A, 0x4FA3D8, 0x5B6FD0, 0x9B6BC9, 0xE07BA4, 0x8C8A84};
uint16_t tape_colour(int k) { return H(TAPE[k]); }
void shelf_back(void) { sheet(0, 17, 240, 173, 0x4A2A18, 0x331B0F, M_WOOD); }
static void reel(float x, float y, float turn)
{
    disc(x, y, 8.5f, H(0xF1EEE6)), disc(x, y, 6.0f, H(0x1A1A1D));
    for (int i = 0; i < 6; i++) {
        const float a = turn + (float)i / 6.0f;
        line(x + cosr(a) * 6.0f, y + sinr(a) * 6.0f, x + cosr(a) * 3.8f, y + sinr(a) * 3.8f, 1.8f, H(0xF1EEE6));
    }
}
void cassette(const cassette_t *c, int y0, int y1)
{
    const clip_t was = clip_now();
    const int X = 14, W = 212, top = was.y0, bot = was.y1, open = y1 - y0 > 26;
    const float y = (float)y0, m = 120.0f;
    const uint16_t ink = H(0x26221E);
    clip(0, y0 > top ? y0 : top, SCR, y1 < bot ? y1 : bot);
    if (c->blank) {
        glaze(0.35f), slab(m, y + 52.0f, 212.0f, 101.0f, 6.0f, BLK_), glaze(1.0f);
        for (int i = 0; i < W; i += 8)
            rect(X + i, y0 + 2, 4, 1, GREY), rect(X + i, y0 + 101, 4, 1, GREY);
        for (int i = 0; i < 99; i += 8)
            rect(X, y0 + 2 + i, 1, 4, GREY), rect(X + W - 1, y0 + 2 + i, 1, 4, GREY);
        centre_big(120, y0 + 5, "+ new song", c->hot ? WHITE : GREY);
        reel(76.0f, y + 58.0f, 0.0f), reel(164.0f, y + 58.0f, 0.0f);
        glaze(0.55f), slab(m, y + 58.0f, 120.0f, 24.0f, 12.0f, H(0x24140C)), glaze(1.0f);
        clip_to(was);
        return;
    }
    soft(m, y + 53.0f, 210.0f, 100.0f, 6.0f, 4.0f, 0.6f);
    slab(m, y + 52.0f, 212.0f, 102.0f, 6.0f, H(0x101012));
    sheet(X + 1, y0 + 4, W - 2, open ? 96 : 20, 0x3A3B41, 0x232428, M_PLASTIC);
    glaze(0.3f), slab(m, y + 2.0f, 204.0f, 1.0f, 0.5f, WHITE), glaze(1.0f);
    /* the paper label: the title on top, bands of the tape's colour below it */
    slab(m, y + 42.0f, 196.0f, 75.0f, 4.0f, H(0xF4ECD9));
    rect(22, y0 + 24, 196, 40, H(TAPE[c->colour])), rect(22, y0 + 28, 196, 2, H(0xF4ECD9)), rect(22, y0 + 32, 196, 1, H(0xF4ECD9));
    slab(29.0f, y + 13.0f, 6.0f, 13.0f, 1.0f, H(TAPE[c->colour]));
    text(37, y0 + 6, c->title, ink, 1);
    if (c->deck)                                           /* the one in the deck */
        lamp(207.0f, y + 14.0f, 3.2f, 0xFF3322, c->on ? 1.0f : 0.55f);
    if (open) {
        slab(m, y + 49.0f, 124.0f, 27.0f, 13.5f, H(0xF4ECD9)), slab(m, y + 49.0f, 120.0f, 24.0f, 12.0f, H(0x18181B));
        reel(76.0f, y + 49.0f, c->turn), reel(164.0f, y + 49.0f, c->turn);
        /* the tape on each reel, seen through the window between them: a longer song has more on the second */
        const int lo = y0 + 41 > top ? y0 + 41 : top, end = y1 < bot ? y1 : bot, hi = y0 + 58 < end ? y0 + 58 : end;
        if (hi > lo) {
            clip(94, lo, 146, hi);
            rect(94, y0 + 41, 52, 17, H(0x6A5548));
            disc(76.0f, y + 49.0f, 44.0f - 20.0f * c->full, H(0x2A1C16)), disc(164.0f, y + 49.0f, 24.0f + 20.0f * c->full, H(0x2A1C16));
        }
        clip(0, y0 > top ? y0 : top, SCR, end);
        glaze(0.10f), quad((float[]){94.0f, y + 40.0f, 120.0f, y + 40.0f, 108.0f, y + 58.0f, 94.0f, y + 58.0f}, WHITE), glaze(1.0f);
        text(27, y0 + 66, c->about, ink, 0);
        /* the thick part at the bottom, with its holes, and a lamp for each doodad */
        quad((float[]){44.0f, y + 83.0f, 196.0f, y + 83.0f, 204.0f, y + 102.0f, 36.0f, y + 102.0f}, H(0x141416));
        quad((float[]){45.0f, y + 84.5f, 195.0f, y + 84.5f, 202.5f, y + 102.0f, 37.5f, y + 102.0f}, H(0x34353B));
        for (int i = 0; i < c->ndood; i++)
            slab(m + ((float)i - (float)(c->ndood - 1) * 0.5f) * 15.0f, y + 93.0f, 11.0f, 7.0f, 2.0f, c->dood[i]);
        disc(52.0f, y + 94.0f, 3.0f, BLK_), disc(188.0f, y + 94.0f, 3.0f, BLK_);
        screw(20.0f, y + 96.0f, 2.8f, 0.1f), screw(220.0f, y + 96.0f, 2.8f, 0.3f);
        if (c->hot)
            for (int i = 0; i < 2; i++)
                rect(X - 3, y0 + 8, 2, 90, WHITE), rect(X + W + 1, y0 + 8, 2, 90, WHITE);
    }
    clip_to(was);
}

/* ================================================================ the mixer === */
#define FADE0 180.0f                                       /* a fader's cap at the bottom, and how far it goes up */
#define FADE 86.0f
void mixer_back(int x0, int w, int n)
{
    sheet(0, 17, 240, 173, 0x34373C, 0x202226, M_PLASTIC);
    for (int i = 0; i <= n; i++) {
        const int x = x0 + i * w;
        rect(x - 1, 17, 1, 173, H(0x141518)), rect(x, 17, 1, 173, H(0x4A4E55));
    }
    for (int i = 0; i < n; i++) {
        const float m = (float)(x0 + i * w) + (float)w * 0.5f, f = m - 3.0f;
        soft(m, 46.0f, 15.0f, 15.0f, 7.0f, 4.0f, 0.5f);
        ticks(m, 45.0f, 9.5f, 11.0f, 3, 1.0f, H(0x9EA3AB));
        for (int k = 0; k <= 10; k++) {                    /* the fader's scale: a long line at the level a doodad starts with */
            const float y = FADE0 - FADE * (float)k * 0.1f;
            rect((int)f - 7, (int)y, 4, 1, H(0x6A6E76)), rect((int)f + 4, (int)y, 3, 1, H(0x6A6E76));
        }
        rect((int)f - 9, (int)(FADE0 - FADE * 100.0f / 127.0f), 6, 1, WHITE);
        slab(f, FADE0 - FADE * 0.5f, 4.0f, FADE + 8.0f, 2.0f, H(0x54585F)), slab(f, FADE0 - FADE * 0.5f - 0.5f, 3.0f, FADE + 7.0f, 1.5f, BLK_);
    }
}
void mixer_tape(int x, int w, const char *title, uint16_t rgb)     /* a strip of paper tape with its title */
{
    const float m = (float)x + (float)w * 0.5f;
    soft(m, 27.0f, (float)w - 4.0f, 13.0f, 1.0f, 2.0f, 0.5f);
    slab(m, 26.0f, (float)w - 3.0f, 14.0f, 1.0f, mix(H(0xF4ECD9), rgb, 0.35f));
    centre(x + w / 2, 20, title, H(0x26221E));
}
static void key_cap(float x, const char *s, uint32_t c, int on)
{
    slab(x, 66.0f, 12.0f, 13.0f, 2.0f, BLK_);
    if (on)
        glaze(0.25f), slab(x, 65.5f, 16.0f, 17.0f, 4.0f, H(c)), glaze(1.0f);
    slab(x, 65.5f, 10.5f, 11.5f, 1.5f, on ? H(c) : H(0x5A5E66));
    centre((int)x, 60, s, on ? BLK_ : H(0xD8DBE0));
}
void mixer_strip(int x, int w, const strip_t *q)
{
    const float m = (float)x + (float)w * 0.5f, f = m - 3.0f, y = FADE0 - FADE * q->level, a = 0.375f + q->pan * 0.75f;
    if (q->hot)
        glaze(0.12f), slab(m, 111.5f, (float)w - 1.0f, 155.0f, 0.5f, WHITE), glaze(1.0f);
    disc(m, 45.0f, 8.0f, H(0x141416)), disc(m, 44.6f, 6.6f, H(0x34363B));
    line(m + cosr(a) * 2.0f, 45.0f + sinr(a) * 2.0f, m + cosr(a) * 7.2f, 45.0f + sinr(a) * 7.2f, 2.0f, q->rgb);
    key_cap(m - 7.0f, "M", 0xFF5A45, q->mute), key_cap(m + 7.0f, "S", 0xFFD23C, q->solo);
    for (int k = 0; k < 12; k++) {                         /* its lamps, green to red */
        const int on = q->hit * 12.0f > (float)k + 0.3f;
        const uint32_t c = k > 10 ? 0xFF4030 : k > 8 ? 0xFFC030 : 0x4CE070;
        rect((int)m + 7, 176 - k * 7, 4, 5, on ? H(c) : mix(H(c), BLK_, 0.82f));
    }
    soft(f + 0.5f, y + 2.0f, 13.0f, 19.0f, 3.0f, 3.0f, 0.55f);
    slab(f, y, 14.0f, 19.0f, 2.5f, H(0x0E0E10));
    slab(f, y, 12.5f, 17.5f, 2.0f, q->heard ? H(0xC9CCD2) : H(0x74777D));
    rect((int)(f - 6.0f), (int)y - 5, 12, 3, q->heard ? H(0xECEEF1) : H(0x868990)), rect((int)(f - 6.0f), (int)y + 3, 12, 3, H(0x8E9198));
    rect((int)(f - 6.0f), (int)y - 1, 12, 2, q->heard ? q->rgb : BLK_);
    if (q->hot)
        rect(x, 17, 2, 173, WHITE), rect(x + w - 3, 17, 2, 173, WHITE), rect(x, 188, w - 1, 2, WHITE), rect(x, 17, w - 1, 2, WHITE);
}
