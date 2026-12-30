/* SPDX-License-Identifier: GPL-3.0-only */
/* Plays the song and records the keys into it. player_tick() runs once every tick (96 a beat), between stretches of
 * sound, on the audio side. Everything it plays goes out through sound.h. */
#ifndef PLAYER_H
#define PLAYER_H
#include "song.h"
#define NKEY 27
typedef struct {
    uint8_t on, loop, rec;              /* loop: the scene goes round; else on to the end of the song */
    int16_t countin;                    /* ticks still to count before recording */
    int8_t next;                        /* the scene to play when this one ends, -1 none */
    uint8_t scene, rep, trk;            /* trk: the doodad the keys play and REC writes to */
    int32_t pos;                        /* the next tick to play in the scene */
    uint32_t clock;
    uint32_t moved;                     /* counts scene changes: the screen follows */
    uint32_t edits;                     /* counts recorded notes */
    uint8_t full;                       /* a note was lost: the song holds no more */
} player_t;
typedef struct { uint8_t on, trk, pitch, vel, rec, scene, kit; uint16_t at; uint32_t t0; } held_t;
extern player_t pl;
extern held_t held[NKEY];
void player_init(song_t *s);
void player_song(int scene);            /* play from this scene to the end */
void player_loop(int scene, int rec);   /* loop this scene; rec: count a bar in, then record */
void player_stop(void);
void player_rec(int on);                /* while playing */
void player_goto(int scene);            /* play it when the scene playing now ends */
void player_tick(void);
void player_key(int k, int on, int pitch, int vel);
void player_preview(int trk, int pitch, int vel);   /* a short note, to hear an edit */
void player_swapped(int scene);         /* this scene and the next changed places: what plays goes on playing */
int player_scene_ticks(void);           /* the playing scene's length */
int player_sounding(void);              /* the notes sounding from clips (the tests) */
#endif
