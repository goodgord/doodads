/* SPDX-License-Identifier: GPL-3.0-only */
/* Doodads on the FM-1: its keys, buttons and knobs to the instrument, and the instrument's sound, screen and lights back.
 * Built into fm1-base's one file (device/unity.c), so its lcd.c and gfx.c are in scope. */
#include "bridge.h"
static uint32_t in_keys, in_btn, frame_ms;
static volatile uint8_t quiet = 1;
static uint8_t swept;

void app_init(void)
{
    dd_start(plat_ticks24());
    if (plat_cpu2_set(1) == 0)
        dd_cores(plat_cpu2_run, plat_cpu2_wait, plat_cpu2_sync, plat_ticks24);
    quiet = 0;
}

/* ---- the sound, in the audio interrupt ---- */
#define FULL 4194303.0f                                    /* 1.0 at the converter: LOOM-8's level, with as much again above it */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float l[APP_BLOCK], r[APP_BLOCK], gain;
    const float to = (float)master_q12 * (FULL / 4096.0f);
    const uint32_t t0 = plat_ticks24();
    uint32_t i, pkt;
    int port;
    while (plat_midi_in(&pkt, &port))                      /* (not played yet) */
        ;
    if (quiet || n > APP_BLOCK) {
        for (i = 0; i < 2u * n; i++)
            lr[i] = 0;
        gain = 0.0f;
        return;
    }
    dd_render(l, r, n);
    for (i = 0; i < n; i++) {
        float a, b;
        gain += (to - gain) * 0.0045f;                     /* MASTER turned does not click */
        a = l[i] * gain, b = r[i] * gain;
        lr[2u * i] = (int32_t)(a > 2.0f * FULL ? 2.0f * FULL : a < -2.0f * FULL ? -2.0f * FULL : a);
        lr[2u * i + 1u] = (int32_t)(b > 2.0f * FULL ? 2.0f * FULL : b < -2.0f * FULL ? -2.0f * FULL : b);
    }
#ifdef PLAT_HOST
    (void)t0;                                              /* (the simulator plays the same whatever else the computer does) */
#else
    dd_busy((plat_ticks24() - t0) * 100u / (n * 544u), n); /* (544 ticks of 24 MHz a frame) */
#endif
}
void app_panic(void) { quiet = 1; }                        /* an update is about to write the flash */

/* ---- the screen ---- */
void app_show(int x, int y, int w, int h, const uint16_t *px)    /* core/gfx.h: a strip, its rows 240 apart */
{
    uint16_t *to = cv_px;
    lcd_sync();                                            /* the strip before may still be on its way from cv_px */
    for (int j = 0; j < h; j++, px += 240)
        for (int i = 0; i < w; i++)
            *to++ = swap16(px[i]);
    lcd_blit((uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, cv_px);
}
void app_ui_init(void)                                     /* after the splash, and after an update that did not happen */
{
    lcd_fill(0, 0, 240, 240, 0);
    dd_repaint();
    frame_ms = plat_ms();
    quiet = 0;
}
void app_say(const char *a, const char *b) { (void)a, (void)b; }

/* ---- the controls ---- */
static void input(void)
{
    const uint32_t keys = plat_keys(), btn = plat_buttons();
    int32_t e;
    for (int k = 0; k < NB; k++)                           /* buttons first: SEL held makes a key louder */
        if ((btn ^ in_btn) >> k & 1u)
            dd_button(k, (int)(btn >> k & 1u));
    for (int k = 0; k < NKEYS; k++)
        if ((keys ^ in_keys) >> k & 1u)
            dd_key(k, (int)(keys >> k & 1u));
    for (int k = 0; k < NE; k++)
        if ((e = plat_enc(k)) != 0)
            dd_enc(k, e);
    in_keys = keys, in_btn = btn;
    if (!swept)
        plat_glow(1), swept = 1;                           /* the buttons can be read in the dark */
    plat_leds(btn | dd_lights(), keys);
}
void app_input_only(void) { input(); }
void app_frame(void)
{
    const uint32_t now = plat_ms();
    input();
    dd_frame(now - frame_ms);
    frame_ms = now;
}
int app_expect(const char *what, int *got) { return dd_ask(what, got); }
