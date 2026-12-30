/* SPDX-License-Identifier: GPL-3.0-only */
/* The doodads themselves. Each has a face, moves when it plays, and shows some of its knobs. */
#include "gfx.h"
#include "sound.h"
#define INK C(0x22, 0x1C, 0x2A)
#define CREAM C(0xFF, 0xF4, 0xE2)
#define S1(t, ms) sound_sin((float)((t) % (ms)) / (float)(ms))
static uint32_t T;
static int blink(uint32_t off) { return (T + off) % 3700 < 130; }
static void eyes(float x, float y, float gap, float r, float lx, float ly)
{
    for (int s = -1; s < 2; s += 2) {
        float ex = x + (float)s * gap;
        if (blink(0)) {
            line(ex - r, y, ex + r, y, 2.5f, INK);
            continue;
        }
        disc(ex, y, r, WHITE);
        disc(ex + lx * r * 0.4f, y + ly * r * 0.4f, r * 0.55f, INK);
        disc(ex + lx * r * 0.4f - r * 0.2f, y + ly * r * 0.4f - r * 0.22f, r * 0.18f, WHITE);
    }
}
static void mouth(float x, float y, float w, float open)
{
    if (open < 0.12f)
        arc(x, y - w * 0.35f, w, w * 0.6f, 0.08f, 0.42f, 2.6f, INK);
    else {
        oval(x, y, w * (1.0f - open * 0.15f), 2.0f + open * w * 0.85f, INK);
        oval(x, y + open * w * 0.4f, w * 0.55f, open * w * 0.36f, C(0xE8, 0x5D, 0x6C));
    }
}
static void shadow(float w) { oval(0.0f, 50.0f, w, 4.5f, C(0x0A, 0x0A, 0x12)); }
static void note_sign(float x, float y, uint16_t c)
{
    oval(x, y, 4.0f, 3.0f, c);
    line(x + 3.2f, y, x + 3.2f, y - 13.0f, 1.8f, c);
    line(x + 3.2f, y - 13.0f, x + 8.0f, y - 9.0f, 2.2f, c);
}

static void thumper(uint16_t c, uint16_t d, float hit, int last)
{
    float b = 42.0f + hit * 3.0f, l = last & 1 ? hit : hit * 0.2f, r = last & 1 ? hit * 0.2f : hit;
    shadow(44.0f);
    line(-24.0f, 34.0f, -32.0f, 49.0f, 7.0f, d), line(24.0f, 34.0f, 32.0f, 49.0f, 7.0f, d);
    /* cymbals for ears */
    line(-30.0f, -26.0f, -42.0f, -42.0f, 3.0f, GREY), line(30.0f, -26.0f, 42.0f, -42.0f, 3.0f, GREY);
    oval(-43.0f, -43.0f + l * 3.0f, 15.0f, 4.0f, C(0xF5, 0xC8, 0x4C)), oval(43.0f, -43.0f + r * 3.0f, 15.0f, 4.0f, C(0xF5, 0xC8, 0x4C));
    disc(0.0f, 4.0f, b, d), disc(0.0f, 4.0f, b - 3.0f, c), disc(0.0f, 4.0f, b - 9.0f, CREAM);
    for (int i = 0; i < 8; i++) {
        float a = (float)i / 8.0f + 0.0625f;
        disc(sound_sin(a + 0.25f) * (b - 6.0f), 4.0f + sound_sin(a) * (b - 6.0f), 2.6f, C(0xF5, 0xC8, 0x4C));
    }
    disc(-18.0f, 14.0f, 5.0f, mix(CREAM, c, 0.6f)), disc(18.0f, 14.0f, 5.0f, mix(CREAM, c, 0.6f));
    eyes(0.0f, -3.0f, 12.0f, 7.0f, 0.0f, hit);
    mouth(0.0f, 17.0f, 10.0f, hit);
    /* sticks */
    line(-62.0f, 8.0f, -36.0f, -22.0f + l * 24.0f, 4.0f, C(0xB9, 0x82, 0x4E)), disc(-36.0f, -22.0f + l * 24.0f, 4.5f, CREAM);
    line(62.0f, 8.0f, 36.0f, -22.0f + r * 24.0f, 4.0f, C(0xB9, 0x82, 0x4E)), disc(36.0f, -22.0f + r * 24.0f, 4.5f, CREAM);
}
static void squelcher(uint16_t c, uint16_t d, float hit, const float *v)
{
    float w = 46.0f + hit * 8.0f + S1(T, 2600) * 1.5f, h = 34.0f - hit * 7.0f, o = 0.25f + v[0] * 0.55f + hit * 0.4f;
    float k = S1(T, 900) * (1.0f + v[1] * 4.0f);
    shadow(56.0f);
    slab(0.0f, 41.0f, w * 2.3f, 17.0f, 8.0f, d);
    oval(0.0f, 16.0f, w, h, c);
    slab(0.0f, 36.0f, w * 2.1f, 20.0f, 10.0f, c);
    /* eyes on stalks */
    for (int s = -1; s < 2; s += 2) {
        float x = (float)s * 20.0f;
        line(x, 0.0f, x + k, -30.0f + hit * 8.0f, 8.0f, c);
        disc(x + k, -34.0f + hit * 8.0f, 12.0f, c);
    }
    eyes(k, -34.0f + hit * 8.0f, 20.0f, 9.0f, k * 0.15f, 0.2f);
    /* a mouth that opens with the cutoff */
    oval(0.0f, 20.0f, 30.0f, 4.0f + o * 14.0f, INK);
    oval(4.0f, 22.0f + o * 9.0f, 16.0f, o * 6.0f, C(0xE8, 0x5D, 0x6C));
    slab(-9.0f, 19.0f - o * 11.0f, 7.0f, 7.0f, 1.5f, WHITE), slab(9.0f, 19.0f - o * 11.0f, 7.0f, 7.0f, 1.5f, WHITE);
    oval(-30.0f, 2.0f, 7.0f, 4.0f, mix(c, WHITE, 0.55f));
    disc(-38.0f, 33.0f, 3.0f, mix(c, WHITE, 0.35f)), disc(41.0f, 30.0f, 4.0f, mix(c, WHITE, 0.35f));
    line(35.0f, 42.0f, 35.0f, 47.0f + (S1(T, 1800) + 1.0f) * 2.0f, 6.0f, c);
}
static void star(float x, float y, float r, uint16_t c)
{
    line(x - r, y, x + r, y, r * 0.4f, c), line(x, y - r, x, y + r, r * 0.4f, c), disc(x, y, r * 0.4f, c);
}
static void tinkler(uint16_t c, uint16_t d, float hit, int last)
{
    float sw = S1(T, 420) * hit * 12.0f;
    shadow(38.0f);
    ring(0.0f, -44.0f, 7.0f, 4.0f, d);
    disc(sw * 1.8f, 42.0f, 8.0f, d);
    disc(sw * 0.4f, -12.0f, 26.0f, c);
    quad((float[]){-26.0f + sw * 0.4f, -12.0f, 26.0f + sw * 0.4f, -12.0f, 40.0f + sw, 34.0f, -40.0f + sw, 34.0f}, c);
    slab(sw, 34.0f, 90.0f, 9.0f, 4.5f, d);
    line(-17.0f + sw * 0.4f, -14.0f, -25.0f + sw * 0.8f, 18.0f, 5.0f, mix(c, WHITE, 0.6f));
    eyes(sw * 0.7f, -4.0f, 10.0f, 6.5f, sw * 0.08f, 0.0f);
    mouth(sw * 0.8f, 13.0f, 8.0f, hit * 0.8f);
    for (int i = 0; i < 4; i++) {
        static const int8_t P[4][2] = {{-55, -18}, {54, -30}, {-48, 14}, {58, 8}};
        float r = 3.0f + (i == (last & 3) ? hit * 8.0f : 0.0f) + S1(T + (uint32_t)i * 400u, 1600);
        star((float)P[i][0], (float)P[i][1] - hit * 5.0f, r, mix(c, WHITE, 0.5f));
    }
}
static void stacker(uint16_t c, uint16_t d, float hit, const float *v)
{
    int n = 3 + (int)(v[2] * 2.9f);                        /* a block for more voices, slipped by the detune */
    float h = 66.0f / (float)n, slip = 3.0f + v[1] * 14.0f;
    shadow(46.0f);
    for (int i = 0; i < n; i++) {
        float x = (i & 1 ? slip : -slip) * (0.4f + 0.6f * (float)i / (float)n), y = 46.0f - h * ((float)i + 0.5f);
        y -= hit * (float)i * 3.0f;
        uint16_t b = i % 3 == 0 ? c : i % 3 == 1 ? mix(c, d, 0.45f) : mix(c, WHITE, 0.35f);
        slab(x, y + 1.5f, 84.0f - (float)i * 3.0f, h, 5.0f, d);
        slab(x, y, 84.0f - (float)i * 3.0f, h - 2.0f, 5.0f, b);
        for (int k = 0; k < 3; k++)
            disc(x - 31.0f + (float)k * 7.0f, y, 1.8f, d);
    }
    {
        float x = (n & 1 ? slip : -slip) * 0.8f, y = -31.0f - hit * (float)n * 3.0f;
        slab(x, y + 1.5f, 58.0f, 30.0f, 9.0f, d), slab(x, y, 58.0f, 28.0f, 9.0f, C(0xFF, 0xC8, 0x57));
        eyes(x, y - 2.0f, 12.0f, 6.5f, x * -0.04f, hit);
        mouth(x, y + 8.0f, 6.0f, hit * 0.6f);
    }
}
static void sweeper(uint16_t c, uint16_t d, float hit, const float *v)
{
    float a = S1(T, 2400) * (7.0f + hit * 8.0f), top = -a * 0.9f;
    shadow(50.0f);
    line(top, -48.0f, a * 0.3f, -6.0f, 6.0f, C(0xB9, 0x82, 0x4E));
    disc(top, -48.0f, 4.5f, d);
    /* bristles in the shape of a wave */
    for (int i = -7; i <= 7; i++) {
        float x = (float)i * 5.2f, k = sound_sin((float)i * (0.05f + v[1] * 0.12f) + (float)(T % 1200) / 1200.0f);
        line(x * 0.75f + a * 0.5f, 18.0f, x * 1.15f + a + a * 0.4f, 40.0f + k * (4.0f + hit * 5.0f), 5.0f,
             i & 1 ? C(0xF7, 0xD0, 0x7A) : C(0xE9, 0xB3, 0x52));
    }
    slab(a * 0.4f, 4.0f, 70.0f, 34.0f, 12.0f, d), slab(a * 0.4f, 3.0f, 66.0f, 30.0f, 11.0f, c);
    slab(a * 0.45f, 20.0f, 62.0f, 6.0f, 3.0f, CREAM);
    eyes(a * 0.4f, -1.0f, 13.0f, 7.5f, a * 0.09f, 0.3f);
    mouth(a * 0.4f, 11.0f, 7.0f, hit * 0.7f);
    for (int s = -1; s < 2; s += 2)                        /* dust */
        for (int i = 0; i < 3; i++)
            disc((float)s * (50.0f + (float)i * 6.0f) + a, 42.0f - (float)(i * 5) - hit * 8.0f, 3.5f - (float)i, mix(BACK, c, 0.55f));
}
static void swirler(uint16_t c, uint16_t d, float hit, const float *v)
{
    static float turn;
    turn += 0.004f + v[3] * 0.03f + hit * 0.02f;
    turn -= turn >= 1.0f ? 1.0f : 0.0f;
    shadow(48.0f);
    for (int i = 0; i < 7; i++) {                          /* pipes */
        float h = 14.0f + (float)(i < 4 ? i : 6 - i) * 6.0f + (i % 3 == 0 ? hit * 6.0f : 0.0f), x = (float)(i - 3) * 11.0f;
        slab(x, -18.0f - h * 0.5f, 8.5f, h + 12.0f, 3.0f, C(0xF5, 0xD5, 0x7E));
        slab(x, -18.0f, 4.0f, 6.0f, 1.0f, INK);
        if (hit > 0.15f && i % 3 == 0)
            disc(x, -30.0f - h - (1.0f - hit) * 10.0f, 2.0f + hit * 2.5f, mix(BACK, WHITE, hit));
    }
    slab(0.0f, 18.0f, 92.0f, 62.0f, 8.0f, d), slab(0.0f, 17.0f, 86.0f, 57.0f, 7.0f, c);
    disc(-19.0f, 17.0f, 22.0f, d), disc(-19.0f, 17.0f, 19.0f, INK);
    for (int i = 0; i < 3; i++) {
        float a = turn + (float)i / 3.0f;
        float x = -19.0f + sound_sin(a + 0.25f) * 10.0f, y = 17.0f + sound_sin(a) * 10.0f;
        line(-19.0f, 17.0f, x * 1.0f, y, 8.0f, mix(c, WHITE, 0.45f));
    }
    disc(-19.0f, 17.0f, 4.0f, CREAM);
    eyes(23.0f, 9.0f, 9.0f, 6.5f, S1(T, 1900) * 0.8f, 0.0f);
    mouth(23.0f, 28.0f, 9.0f, hit * 0.9f);
}
static void twanger(uint16_t c, uint16_t d, float hit, int last)
{
    shadow(38.0f);
    /* neck up to the right, as a banjo is held */
    line(8.0f, 0.0f, 46.0f, -42.0f, 11.0f, C(0x8A, 0x56, 0x36));
    line(43.0f, -39.0f, 53.0f, -50.0f, 15.0f, d);
    for (int i = 0; i < 2; i++)
        disc(41.0f + (float)i * 9.0f, -52.0f + (float)i * 0.5f, 3.0f, CREAM), disc(56.0f + (float)i * 4.0f, -38.0f - (float)i * 9.0f, 3.0f, CREAM);
    for (int i = 1; i < 5; i++) {
        float x = 12.0f + (float)i * 7.0f, y = -4.4f - (float)i * 7.7f;
        line(x - 4.0f, y - 3.6f, x + 4.0f, y + 3.6f, 1.5f, CREAM);
    }
    disc(-10.0f, 14.0f, 36.0f, d), disc(-10.0f, 14.0f, 33.0f, c), disc(-10.0f, 14.0f, 27.0f, CREAM);
    eyes(-14.0f, 5.0f, 10.0f, 6.0f, 0.6f, -0.5f);
    mouth(-14.0f, 24.0f, 8.0f, hit * 0.8f);
    for (int i = 0; i < 3; i++) {                          /* strings: the one played shakes */
        float o = (float)(i - 1) * 3.0f, w = (i == last % 3 ? S1(T, 60) * hit * 5.0f : 0.0f);
        float x0 = -26.0f + o, y0 = 32.0f + o, x1 = 47.0f + o * 0.6f, y1 = -45.0f + o * 0.6f, mx = (x0 + x1) * 0.5f + w, my = (y0 + y1) * 0.5f + w;
        line(x0, y0, mx, my, 1.3f, INK), line(mx, my, x1, y1, 1.3f, INK);
    }
    line(-32.0f, 27.0f, -20.0f, 39.0f, 4.0f, d);
}
static void clanger(uint16_t c, uint16_t d, float hit, int last)
{
    float j = S1(T, 70) * hit * 3.0f, m = hit > 0.7f ? (1.0f - hit) * 3.0f : 1.0f;
    shadow(40.0f);
    line(-14.0f, 36.0f, -14.0f, 48.0f, 8.0f, d), line(14.0f, 36.0f, 14.0f, 48.0f, 8.0f, d);
    slab(-16.0f, 49.0f, 18.0f, 6.0f, 3.0f, d), slab(16.0f, 49.0f, 18.0f, 6.0f, 3.0f, d);
    for (int i = 0; i < 4; i++)                            /* a spring and a bulb */
        line(j + (i & 1 ? 5.0f : -5.0f), -32.0f - (float)i * 4.0f, j + (i & 1 ? -5.0f : 5.0f), -36.0f - (float)i * 4.0f, 2.0f, GREY);
    disc(j * 2.0f, -52.0f, 5.5f, mix(C(0x8A, 0x2A, 0x2A), C(0xFF, 0xE0, 0x66), hit));
    quad((float[]){-30.0f + j, -28.0f, 30.0f + j, -28.0f, 38.0f + j, 36.0f, -38.0f + j, 36.0f}, d);
    quad((float[]){-27.0f + j, -25.0f, 27.0f + j, -25.0f, 34.5f + j, 33.0f, -34.5f + j, 33.0f}, c);
    slab(j, -28.0f, 70.0f, 8.0f, 4.0f, d);
    line(-20.0f + j, -18.0f, -25.0f + j, 22.0f, 4.0f, mix(c, WHITE, 0.6f));
    disc(-27.0f + j, 27.0f, 2.2f, d), disc(27.0f + j, 27.0f, 2.2f, d);
    eyes(j, -7.0f, 12.0f, 8.0f, last & 1 ? 0.7f : -0.7f, 0.0f);
    slab(j, 16.0f, 30.0f, 6.0f + hit * 6.0f, 2.0f, INK);
    for (int i = -1; i < 2; i++)
        line(j + (float)i * 7.0f, 13.0f, j + (float)i * 7.0f, 19.0f, 1.5f, c);
    line(64.0f, 26.0f, 36.0f + m * 20.0f, 2.0f - m * 16.0f, 4.0f, C(0xB9, 0x82, 0x4E));   /* the mallet */
    slab(35.0f + m * 20.0f, 0.0f - m * 16.0f, 13.0f, 13.0f, 5.0f, C(0xE8, 0x5D, 0x6C));
    if (hit > 0.3f)
        for (int i = -1; i < 2; i++)
            line(-46.0f, (float)i * 11.0f, -52.0f - hit * 6.0f, (float)i * 15.0f, 2.5f, WHITE);
}
static void crooner(uint16_t c, uint16_t d, float hit, const float *v)
{
    float o = hit > 0.12f ? 0.45f + hit * 0.55f : 0.0f, up = -hit * 4.0f;
    shadow(36.0f);
    quad((float[]){-20.0f, 28.0f, 20.0f, 28.0f, 34.0f, 49.0f, -34.0f, 49.0f}, INK);
    quad((float[]){-6.0f, 30.0f, 6.0f, 30.0f, 0.0f, 48.0f, 0.0f, 48.0f}, WHITE);
    quad((float[]){-12.0f, 31.0f, 0.0f, 35.0f, 0.0f, 38.0f, -12.0f, 42.0f}, C(0xE8, 0x5D, 0x6C));
    quad((float[]){0.0f, 35.0f, 12.0f, 31.0f, 12.0f, 42.0f, 0.0f, 38.0f}, C(0xE8, 0x5D, 0x6C));
    oval(0.0f, 2.0f + up, 36.0f, 33.0f, d), oval(0.0f, 1.0f + up, 34.0f, 31.0f, c);
    /* a quiff */
    oval(-8.0f, -30.0f + up, 26.0f, 10.0f, INK), disc(18.0f, -36.0f + up, 11.0f, INK), disc(23.0f, -40.0f + up, 5.0f, C(0x4A, 0x40, 0x5E));
    if (o > 0.0f)
        for (int s = -1; s < 2; s += 2)                    /* eyes shut for the long notes */
            arc((float)s * 14.0f, -5.0f + up, 7.0f, 6.0f, 0.55f, 0.95f, 2.6f, INK);
    else
        eyes(0.0f, -7.0f + up, 14.0f, 7.0f, 0.4f, 0.3f);
    disc(-22.0f, 7.0f + up, 5.0f, C(0xE9, 0x8F, 0xBF)), disc(22.0f, 7.0f + up, 5.0f, C(0xE9, 0x8F, 0xBF));
    if (o > 0.0f) {
        oval(0.0f, 15.0f + up, 8.0f + v[1] * 6.0f, 4.0f + o * 9.0f, INK);
        oval(0.0f, 19.0f + up + o * 3.0f, 6.0f, o * 4.0f, C(0xE8, 0x5D, 0x6C));
    } else
        mouth(0.0f, 14.0f + up, 9.0f, 0.0f);
    line(50.0f, 48.0f, 44.0f, 14.0f, 3.0f, GREY), line(44.0f, 14.0f, 30.0f, 22.0f, 5.0f, DIM), disc(27.0f, 23.0f, 7.5f, GREY);
    if (hit > 0.1f)
        note_sign(-54.0f, 6.0f - (1.0f - hit) * 26.0f, mix(BACK, WHITE, hit)), note_sign(46.0f, -14.0f - (1.0f - hit) * 26.0f, mix(BACK, c, hit));
}
static void fistful(uint16_t c, uint16_t d, float hit, int last)
{
    static const uint16_t tip[4] = {C(0xFA, 0xC7, 0x75), C(0x5D, 0xCA, 0xA5), C(0x85, 0xB7, 0xEB), C(0xAF, 0xA9, 0xEC)};
    shadow(36.0f);
    for (int i = 0; i < 4; i++) {                          /* four fingers: the chord's four notes */
        float x = -27.0f + (float)i * 18.0f, y = -24.0f - (i == 1 || i == 2 ? 6.0f : 0.0f) - hit * (float)(4 + (last + i * 5) % 4 * 4);
        line(x, 4.0f, x, y, 17.0f, d), line(x, 4.0f, x, y, 14.0f, c);
        disc(x, y - 2.0f, 5.5f, tip[i]);
    }
    line(34.0f, 22.0f, 50.0f, 4.0f - hit * 4.0f, 17.0f, d), line(34.0f, 22.0f, 50.0f, 4.0f - hit * 4.0f, 14.0f, c);
    slab(0.0f, 16.0f, 78.0f, 48.0f, 18.0f, d), slab(0.0f, 15.0f, 74.0f, 44.0f, 16.0f, c);
    slab(0.0f, 43.0f, 54.0f, 13.0f, 4.0f, CREAM);
    for (int i = -2; i < 3; i++)
        line((float)i * 10.0f, 39.0f, (float)i * 10.0f, 47.0f, 1.5f, d);
    eyes(0.0f, 9.0f, 14.0f, 7.5f, S1(T, 3100) * 0.7f, hit * -0.8f);
    mouth(0.0f, 25.0f, 10.0f, hit * 0.7f);
}
void art(int type, float x, float y, float scale, float hit, int last, uint32_t t, const float v[4])
{
    uint16_t c = DOODAD[type].rgb, d = mix(c, INK, 0.5f);
    hit = hit > 1.0f ? 1.0f : hit;
    if (x < -90.0f * scale || x > SCR + 90.0f * scale)
        return;
    T = t;
    pen(x, y + S1(t, 2100) * 1.0f, scale);
    switch (type) {
    case D_THUMPER: thumper(c, d, hit, last); break;
    case D_SQUELCHER: squelcher(c, d, hit, v); break;
    case D_TINKLER: tinkler(c, d, hit, last); break;
    case D_STACKER: stacker(c, d, hit, v); break;
    case D_SWEEPER: sweeper(c, d, hit, v); break;
    case D_SWIRLER: swirler(c, d, hit, v); break;
    case D_TWANGER: twanger(c, d, hit, last); break;
    case D_CLANGER: clanger(c, d, hit, last); break;
    case D_CROONER: crooner(c, d, hit, v); break;
    default: fistful(c, d, hit, last); break;
    }
}
