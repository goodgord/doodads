/* SPDX-License-Identifier: GPL-3.0-only */
#include "../core/app.h"
#include "../core/gfx.h"
#include "../core/player.h"
#include "../core/shelf.h"
#include "../core/sound.h"
#include "bridge.h"
#include "store.h"
#include <string.h>
#ifndef PLAT_HOST
#include "fastmath.h"
float sqrtf(float x) { return fm_sqrtf(x); }               /* the chip has the instruction, the compiler wants the function */
void *memmove(void *d, const void *s, size_t n)            /* (fm1-base has memcpy, memset and memcmp) */
{
    char *a = d;
    const char *b = s;
    if (a <= b || a >= b + n)
        return memcpy(d, s, n);                            /* (it goes forwards) */
    while (n--)
        a[n] = b[n];
    return d;
}
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}
#endif
void dd_start(uint32_t seed)
{
    const int at = store_boot();
    app_most = 6000;
    app_start(seed, at);
    if (at < 0)
        app_add_demo();
}
/* the sound is made in an interrupt, which may come at any moment: it waits while a control changes something */
void dd_button(int b, int down) { hold(), app_button(b, down), let_go(); }
void dd_enc(int role, int n) { hold(), app_enc(role, n), let_go(); }
void dd_key(int k, int down) { hold(), app_key(k, down), let_go(); }
void dd_cores(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void), void (*sync)(void), uint32_t (*clock)(void))
{
    const cores_t c = {run, wait, sync, clock};
    sound_cores(&c);
}
void dd_busy(uint32_t pct, uint32_t n) { sound_busy(pct, n); }
void dd_repaint(void) { gfx_forget(); }
void dd_save(void) { app_keep(); }
uint32_t dd_lights(void)
{
    const int p = app_view.page;
    return (uint32_t)(pl.on != 0) << B_PLAY | (uint32_t)(pl.rec != 0) << B_REC | (uint32_t)(p == PG_MAP) << B_HOME |
           (uint32_t)(p == PG_EDIT || p == PG_MIX) << B_EDIT | (uint32_t)(p == PG_SONGS) << B_GLO;
}
int dd_ask(const char *what, int *got)
{
    static const char *const W[] = {"page", "scene", "doodad", "notes", "songs", "playing", "scenes", "tempo", "stored", "recording"};
    const int v[] = {app_view.page, app_view.scene, app_view.trk, app_song.nnote, shelf_count(), pl.on, app_song.nscene, app_song.tempo, store_size(shelf_cur), pl.rec};
    for (int i = 0; i < 10; i++)
        if (!strcmp(what, W[i]))
            return *got = v[i], 1;
    return 0;
}
