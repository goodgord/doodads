/* SPDX-License-Identifier: GPL-3.0-only */
/* The whole instrument, seen from the machine it runs on: controls in, screen and sound out. The buttons, encoders and
 * keys are the FM-1's, in fm1-base's order (include/plat.h), so its platform code can call these directly. */
#ifndef APP_H
#define APP_H
#include "song.h"
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };
#define SCR 240
extern uint16_t app_fb[SCR * SCR];                         /* RGB565 */
extern song_t app_song;
void app_boot(void);                                       /* a new song */
void app_song_changed(void);                               /* app_song was replaced from outside */
void app_start(uint32_t seed, int slot);                   /* app_boot with the song at slot in the deck, if there is one */
int app_add(const void *bytes, uint32_t n);                /* a song from outside goes on the shelf and in the deck; 0: not a song, or no room */
int app_add_demo(void);
void app_keep(void);                                       /* writes the song to its place now, if it has changed */
void app_button(int b, int down);
void app_enc(int role, int n);
void app_key(int k, int down);
void app_frame(uint32_t ms);                               /* about 60 a second: ms since the last */
void app_render(float *l, float *r, uint32_t n);
/* what is in view, for tests and the page */
typedef struct { int trk, scene, page, oct; } view_t;
extern view_t app_view;
enum { PG_CLIP, PG_EDIT, PG_MAP, PG_PANEL, PG_PICK, PG_SONGS, PG_MIX, PG_WRITE, PG_CHORDS };   /* a clip, a clip with the sound's main knobs, the whole song, the doodad, the chooser, the shelf, the mixer, the part writer, its key and chords */
uint32_t app_changes(void);                                /* goes up when the song changes. A second later it is written to its place */
#endif
