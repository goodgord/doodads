/* SPDX-License-Identifier: GPL-3.0-only */
/* The doodads' sound: LOOM-8's engines, drum kits, two send effects and master, without its sequencer.
 * t is a doodad's place in the song. dood[ndood], one past the last, may sound too: the chooser plays it there. */
#ifndef SOUND_H
#define SOUND_H
#include "song.h"
typedef struct { const char *title, *about[2]; uint16_t rgb; } doodad_t;
extern const doodad_t DOODAD[NTYPE];
void sound_init(song_t *s);
void sound_load(int t);                                    /* the song's preset, knobs and level for this doodad */
void sound_drop(int t);                                    /* it plays no more, and gives back its kit */
int sound_room(int type);                                  /* 1: the song may have another of these */
void sound_level(int t);                                   /* after its level, pan or mute changed in the song */
/* the mixer: k is 0 level, 1 pan (its middle is 64), 2 echo, 3 reverb */
int sound_mix(int t, int k);
void sound_mix_turn(int t, int k, int by);
extern uint8_t sound_solo;                                 /* a bit for each doodad soloed. Not kept in the song */
int sound_audible(int t);                                  /* not muted, and no other is soloed alone */
int sound_presets(int type);
const char *sound_preset_title(int type, int k);
/* its knobs, in pages of four: a page it does not have has no title */
const char *sound_page(int t, int page);
int sound_has(int t, int page, int k);                     /* 1: there is a knob there */
void sound_turn(int t, int page, int k, int by);
int sound_knob(int t, int page, int k, int *hi);           /* its value now, *hi its top (0 its bottom) */
void sound_knob_title(int t, int page, int k, char out[20]);
void sound_knob_text(int t, int page, int k, char out[20]);
const char *sound_drum_title(int d);
extern uint8_t sound_drum_sel;                             /* the drum the kit's own pages show: the last one played by hand */
void sound_on(int t, int pitch, int vel, uint32_t tag);
void sound_off(int t, uint32_t tag);
void sound_drum(int t, int d, int vel);
void sound_click(int strong);
void sound_silence(void);
void sound_render(float *l, float *r, uint32_t n);         /* n up to 128, the same every time; the tempo is the song's */
/* a second processor core, if the machine has one: run gives it a job (0: it cannot take it), wait waits until it is done
 * (not 0: it failed), sync makes what one core wrote visible to the other. clock counts 24 million a second */
typedef struct { int (*run)(void (*job)(uint32_t), uint32_t arg); int (*wait)(void); void (*sync)(void); uint32_t (*clock)(void); } cores_t;
void sound_cores(const cores_t *c);                        /* after sound_init; 0: one core */
void sound_busy(uint32_t pct, uint32_t frames);            /* how much of its time the last render took, for how many frames: too much, and less is played */
extern uint8_t sound_voices;                               /* the voices that may sound now: 16, or fewer while it was too busy */
float sound_sin(float turns);
extern uint32_t sound_faults;                              /* blocks thrown away because the sum was not a number */
extern float sound_hit[MAXD];                              /* 1 at a loud note; the screen lets it fall */
extern uint8_t sound_last[MAXD];                           /* the last note's pitch, or the drum */
#endif
