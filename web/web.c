/* SPDX-License-Identifier: GPL-3.0-only */
/* What web/worklet.js calls, and the few C library functions the build needs. */
#include "app.h"
#include "gfx.h"
#include "shelf.h"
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
static uint8_t store[NSONG + 1][SONG_PACKED];              /* the page has the lasting copy, in the browser's storage */
static uint32_t size[NSONG + 1], put_n;
static uint8_t fresh[NSONG + 1];
static int put_to;
int store_size(int i) { return (int)size[i]; }
const uint8_t *store_look(int i, uint32_t *n) { return (*n = size[i]) ? store[i] : 0; }
void store_begin(int i, uint32_t n) { put_to = i, put_n = 0, size[i] = 0, (void)n; }
void store_put(const uint8_t *b, int n) { memcpy(&store[put_to][put_n], b, (size_t)n), put_n += (uint32_t)n; }
int store_end(void) { size[put_to] = put_n, fresh[put_to] = 1; return 1; }
void store_remove(int i) { size[i] = 0, fresh[i] = 1; }
int store_move(int a, int b) { memcpy(store[b], store[a], size[a]), size[b] = size[a], fresh[b] = 1, store_remove(a); return 1; }
EXPORT(places) int w_places(void) { return NSONG; }
EXPORT(store_at) uint8_t *w_store(int i) { return store[i]; }
EXPORT(store_size) int w_has(int i) { return (int)size[i]; }
EXPORT(store_fresh) int w_fresh(void)                      /* a place that changed since it was last asked, or -1 */
{
    for (int i = 0; i < NSONG; i++)
        if (fresh[i]) {
            fresh[i] = 0;
            return i;
        }
    return -1;
}
static char title[24];
EXPORT(title_at) char *w_title(void) { return shelf_title(shelf_cur, title), title; }
EXPORT(nth) int w_nth(int i) { return shelf_slot(i); }
EXPORT(deck) int w_deck(void) { return shelf_cur; }
EXPORT(keep) void w_keep(void) { app_keep(); }
EXPORT(boot) void w_boot(uint32_t seed, int slot) { app_most = 24000, app_start(seed, slot); }
EXPORT(button) void w_button(int b, int down) { app_button(b, !!down); }
EXPORT(enc) void w_enc(int r, int n) { app_enc(r, n); }
EXPORT(key) void w_key(int k, int down) { app_key(k, !!down); }
EXPORT(frame) void w_frame(int ms) { app_frame((uint32_t)ms); }
EXPORT(render) void w_render(int n) { app_render(out[0], out[1], (uint32_t)n); }
EXPORT(sound_at) float *w_sound(void) { return out[0]; }
static uint16_t screen[SCR * SCR];                         /* the FM-1's screen keeps its own picture: this stands for it */
void app_show(int x, int y, int w, int h, const uint16_t *px)
{
    for (int j = 0; j < h; j++)
        memcpy(&screen[(y + j) * SCR + x], px + j * SCR, (size_t)w * 2);
}
EXPORT(screen_at) uint16_t *w_screen(void) { return screen; }
EXPORT(song_bytes) int w_bytes(void) { return (int)sizeof app_song; }
static _Alignas(4) uint8_t inbox[sizeof(song_t)];          /* saved bytes go here first: they may be an older layout */
EXPORT(inbox_at) uint8_t *w_inbox(void) { return inbox; }
EXPORT(store_load) void w_put(int i, int n)               /* the page put its copy in the inbox: packed here, if it is not yet */
{
    if (song_load(&app_spare.song, inbox, (uint32_t)n))
        store_begin(i, 0), song_pack(&app_spare.song, store_put), store_end(), fresh[i] = 0;
}
EXPORT(size_of) int w_size(uint32_t w0, uint32_t w1) { return (int)song_size(w0, w1); }
EXPORT(add) int w_add(int n) { return app_add(inbox, (uint32_t)n); }
EXPORT(demo) int w_demo(void) { return app_add_demo(); }
