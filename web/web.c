/* SPDX-License-Identifier: GPL-3.0-only */
/* What web/worklet.js calls, and the few C library functions the build needs. */
#include "app.h"
#include "gfx.h"
#include <string.h>
void *memcpy(void *restrict d, const void *restrict s, size_t n) { return __builtin_memmove(d, s, n); }
void *memmove(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    if (a < b)
        for (size_t i = 0; i < n; i++) a[i] = b[i];
    else
        while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, size_t n)
{
    for (char *p = d; n; n--) *p++ = (char)c;
    return d;
}
int memcmp(const void *x, const void *y, size_t n)
{
    const unsigned char *a = x, *b = y;
    for (; n; n--, a++, b++)
        if (*a != *b) return *a - *b;
    return 0;
}
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
#define EXPORT(n) __attribute__((export_name(#n)))
static float out[2][128];
EXPORT(boot) void w_boot(void) { app_boot(); }
EXPORT(warm) void w_warm(void) { face_warm(); }
EXPORT(button) void w_button(int b, int down) { app_button(b, !!down); }
EXPORT(enc) void w_enc(int r, int n) { app_enc(r, n); }
EXPORT(key) void w_key(int k, int down) { app_key(k, !!down); }
EXPORT(frame) void w_frame(int ms) { app_frame((uint32_t)ms); }
EXPORT(render) void w_render(int n) { app_render(out[0], out[1], (uint32_t)n); }
EXPORT(sound_at) float *w_sound(void) { return out[0]; }
EXPORT(screen_at) uint16_t *w_screen(void) { return app_fb; }
EXPORT(song_at) song_t *w_song(void) { return &app_song; }
EXPORT(song_bytes) int w_bytes(void) { return (int)sizeof app_song; }
static _Alignas(4) uint8_t inbox[sizeof(song_t)];          /* saved bytes go here first: they may be an older layout */
EXPORT(inbox_at) uint8_t *w_inbox(void) { return inbox; }
EXPORT(load) int w_load(int n) { return app_load(inbox, (uint32_t)n); }
EXPORT(demo) void w_demo(void) { song_demo(&app_song); app_song_changed(); }
EXPORT(changes) int w_changes(void) { return (int)app_changes(); }
