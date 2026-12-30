/* SPDX-License-Identifier: GPL-3.0-only */
/* Writes parts: beats, basslines, chords and arpeggios. What it writes are ordinary notes in a clip. A clip's settings
 * (part_t in song.h) give the same part each time, so a knob can be turned and the part written again. */
#ifndef WRITE_H
#define WRITE_H
#include "song.h"
#define NPROG 12                                           /* chord progressions. scene.prog 0 follows what is played there */
#define NKEYS 24                                           /* song.key: 0 not chosen, then C, C minor, C# .. */
int write_styles(int type);
const char *write_style(int type, int i);
int write_style_of(const song_t *s, int sc, int tr);       /* the clip's style, or the one its doodad starts with */
int write_own(const song_t *s, int sc, int tr);            /* 1: the clip is as it was written, no note changed since */
int write_part(song_t *s, int sc, int tr);                 /* in place of what is there; 0: no room, and its notes stay. Chooses a key and chords if there are none */
int write_again(song_t *s, int sc, int tr);                /* the scene's (-1 every scene's) parts still as written, to new chords; tr -1 all. 0: some had no room */
void write_stamp(song_t *s, int sc, int tr);               /* the clip as it is now counts as written */
void write_chords(const song_t *s, int sc, uint8_t deg[MAXBARS]);  /* the chord in each bar, a step of the scale 0..6 */
void write_chord_text(const song_t *s, int deg, char out[8]);
void write_key_text(int key, char out[12]);
int write_key(const song_t *s);                            /* the key, or a guess from the notes if it is not chosen */
uint16_t write_scale(int key);                             /* its notes: bit 0 C .. bit 11 B; all of them for 0 */
#endif
