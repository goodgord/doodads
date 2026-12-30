/* SPDX-License-Identifier: GPL-3.0-only */
/* Doodads on fm1-base (https://github.com/tidelands/fm1-base): its half of the contract with the platform. This is not
 * core/app.h, which is the instrument itself: fm1/bridge.h leads there. */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "DOODADS"
#define APP_SPLASH_RGB RGB(0xFA, 0xC7, 0x75)
#define APP_BLOCK 256u                                     /* frames at a time: 5.8 ms */
#define APP_CANVAS_PX (240u * 40u)                         /* one strip on its way to the screen (core/gfx.h STRIP) */
#define FM1B_ERASE_SLICED 1                                /* the sound plays on while a song is saved */
/* the panel's calibration, the platform's. The songs have the data area to themselves (store.c) */
enum { OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
#define APP_HOST_EXPECT                                    /* the simulator's checks (fm1/tests) */
int app_expect(const char *what, int *got);
