/* SPDX-License-Identifier: GPL-3.0-only */
/* A song: scenes down, doodads across, one clip where they cross.
 * Notes are kept in one list for the whole song, sorted by scene, doodad and start, so an empty clip costs nothing.
 * Copying a scene copies its notes, so changing the copy leaves the original alone. */
#ifndef SONG_H
#define SONG_H
#include <stdint.h>

#define MAXD 8                          /* doodads in a song at most (LOOM-8's tracks) */
#define NPAGE 6                         /* pages of four knobs a doodad has at most */
#define NDRUM_ 11                       /* the sounds of a kit */
#define NSCENE 32
#define NNOTE 2048
#define PPQ 96                          /* ticks in a beat */
#define T16 (PPQ / 4)                   /* ticks in a sixteenth */
#define BAR (PPQ * 4)                   /* ticks in a bar (4/4) */
#define MAXBARS 16
#define SONG_MAGIC 0x31444F44u          /* "DOD1", the first layout: four doodads (song_load reads it) */
#define SONG_MAGIC2 0x32444F44u         /* "DOD2": before the part writer */
#define SONG_MAGIC3 0x33444F44u         /* "DOD3": a new one when the layout below changes. song_load reads them all */

#define SONG_MAGIC4 0x34444F44u         /* "DOD4": a song as it is stored, packed (song_pack) */
#define SONG_PACKED 15768               /* bytes the largest song packs to */

typedef struct { uint16_t at, len; uint8_t pitch, vel, scene, trk; } note_t;   /* a drum's pitch is its sound, 0..10 */
typedef struct { uint8_t style, busy, varied, seed; uint16_t sum; } part_t;    /* how a clip was written (write.c): style 0 not chosen, seed 0 never */
typedef struct {
    uint8_t bars[MAXD], repeats, title;
    uint8_t prog, spare;                /* prog: the scene's chords, 0 as played */
    part_t part[MAXD];
} scene_t;
/* which instrument a doodad is. Saved by number: a new one goes last */
enum { D_THUMPER, D_SQUELCHER, D_TINKLER, D_STACKER, D_SWEEPER, D_SWIRLER, D_TWANGER, D_CLANGER, D_CROONER, D_FISTFUL, NTYPE };
typedef struct {                        /* a knob at 255: as the preset has it */
    uint8_t type, preset, level;
    uint8_t mix;                        /* 128: muted. The rest is the pan, -64..63 in seven bits, 0 the middle */
    uint8_t knob[NPAGE * 4];
    uint8_t drum[NDRUM_][8];            /* a kit's own: each sound's four knobs, volume, pan, echo, reverb */
} dood_t;
enum { Q_16, Q_8, Q_8T, Q_OFF, NQ };
typedef struct {
    uint32_t magic;
    uint16_t tempo;                     /* beats a minute times 10 */
    uint8_t nscene, quant;
    uint8_t ndood, word[2], colour;      /* its title is two words from shelf.c's lists */
    uint8_t key, ends, spare[2];        /* key: write.h, 0 not chosen. ends: 0 the song goes round until PLAY, 1 it stops */
    dood_t dood[MAXD];
    scene_t scene[NSCENE];
    uint16_t nnote, made;               /* made: songs in the order they were begun, 0 not yet numbered */
    note_t note[NNOTE];
} song_t;

static inline int dood_pan(const dood_t *d) { return ((d->mix & 127) ^ 64) - 64; }

void song_new(song_t *s);
int song_whole(const void *from, uint32_t n);              /* 1: n bytes of a packed song, undamaged */
int song_load(song_t *s, const void *from, uint32_t n);           /* stored bytes, packed or from an older version; 0: not a whole song */
uint32_t song_size(uint32_t w0, uint32_t w1);                     /* how many bytes a stored song has, from its first eight: 0 not a song */
uint32_t song_pack(const song_t *s, void (*put)(const uint8_t *, int));   /* what is in use, given to put a piece at a time; put 0: only counted. The bytes */
static inline int is_kit(const song_t *s, int tr) { return s->dood[tr].type == D_THUMPER; }
void dood_init(dood_t *d, int type);
int song_add_dood(song_t *s);                                     /* dood[ndood], set up already, joins; 0: no room */
int song_remove_dood(song_t *s, int tr);                         /* with its clips; the last one left stays */
int song_add_scene(song_t *s);                                   /* an empty one at the end: its number, -1 no room */
int song_valid(const song_t *s);                                 /* 1: safe to play and edit */
int song_clip(const song_t *s, int sc, int tr, int *n);          /* the clip's first note in note[], *n how many */
int song_add(song_t *s, int sc, int tr, int at, int len, int pitch, int vel);   /* 1 added; same start and pitch: replaced */
int song_find(const song_t *s, int sc, int tr, int at, int pitch);  /* that note's place in note[], -1 none */
int song_change(song_t *s, int i, int at, int pitch);            /* note i moved: 1; 0 when another is there already */
void song_cut(song_t *s, int i);                                 /* note i gone */
void song_clear(song_t *s, int sc, int tr);
int song_repeat(song_t *s, int sc, int tr, int from, int to);     /* the first from bars again and again, up to bar to. 0: no room, and nothing added */
int song_copy_clip(song_t *s, int sc, int tr, int to_sc, int to_tr);   /* its notes and length, in place of what was there; 0: no room, or a kit and not */
void song_swap_scene(song_t *s, int sc);                         /* sc and the one after it change places */
int song_copy_scene(song_t *s, int sc);                          /* a copy at the end: its number, -1 no room */
int song_remove_scene(song_t *s, int sc);                        /* 1 removed (the last one left stays) */
int song_scene_bars(const song_t *s, int sc, int rec_trk);       /* the longest clip with notes; rec_trk (-1 none) counts too */
int song_scene_empty(const song_t *s, int sc);
int song_quant_ticks(int q);
void song_scene_title(const song_t *s, int sc, char out[16]);
extern const char *const TITLE[];
#define NTITLE 9
void song_demo(song_t *s);
#endif
