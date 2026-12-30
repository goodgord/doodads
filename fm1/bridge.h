/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument (core/), as fm1/app.c calls it. Both sides have an app.h, an app_render and an app_frame, so they never meet
 * in one file; core's two are built as dd_render and dd_frame (fm1.toml o2_cflags). */
#ifndef BRIDGE_H
#define BRIDGE_H
#include <stdint.h>
void dd_start(uint32_t seed);                              /* the song written last goes in the deck; the demo, if there are none */
void dd_button(int b, int down);
void dd_enc(int role, int n);
void dd_key(int k, int down);
void dd_frame(uint32_t ms);
void dd_render(float *l, float *r, uint32_t n);
void dd_repaint(void);
void dd_save(void);
uint32_t dd_lights(void);                                  /* the buttons lit: bit B_* */
int dd_ask(const char *what, int *got);                    /* for the simulator's tests */
#endif
