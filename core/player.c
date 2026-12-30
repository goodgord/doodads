/* SPDX-License-Identifier: GPL-3.0-only */
#include "player.h"
#include "sound.h"
#include <string.h>

player_t pl;
held_t held[NKEY];
static song_t *S;
#define NACT 48
static struct { uint32_t tag; uint16_t left; uint8_t on, trk; } act[NACT];   /* notes sounding from clips */
static uint32_t tagn;
/* a note recorded a little early lands on a tick still to come. It has been heard already, so it is skipped once */
#define NSKIP 16
static struct { uint8_t on, scene, trk, pitch; uint16_t at; uint32_t until; } skip[NSKIP];

void player_init(song_t *s)
{
    S = s;
    memset(&pl, 0, sizeof pl);
    memset(held, 0, sizeof held);
    memset(act, 0, sizeof act);
    memset(skip, 0, sizeof skip);
    pl.next = -1;
}
static int cliplen(int sc, int tr) { return S->scene[sc].bars[tr] * BAR; }
int player_scene_ticks(void) { return song_scene_bars(S, pl.scene, pl.rec && pl.trk < S->ndood ? pl.trk : -1) * BAR; }

static void act_off(int i)
{
    if (act[i].on) {
        sound_off(act[i].trk, act[i].tag);
        act[i].on = 0;
    }
}
int player_sounding(void)
{
    int n = 0;
    for (int i = 0; i < NACT; i++)
        n += act[i].on;
    return n;
}
static void begin(int scene)
{
    for (int i = 0; i < NACT; i++)
        act_off(i);
    memset(skip, 0, sizeof skip);
    pl.scene = (uint8_t)scene;
    pl.rep = 0;
    pl.pos = 0;
    pl.next = -1;
    pl.countin = 0;
    pl.on = 1;
    pl.moved++;
}
void player_song(int scene) { begin(scene); pl.loop = 0; pl.rec = 0; }
void player_loop(int scene, int rec)
{
    begin(scene);
    pl.loop = 1;
    pl.rec = (uint8_t)rec;
    pl.countin = rec ? BAR : 0;
}
void player_rec(int on)
{
    if (!pl.on)
        return;
    if (!on)
        for (int k = 0; k < NKEY; k++)                    /* a key still down: keep what was played so far */
            if (held[k].on && held[k].rec)
                player_key(k, 0, 0, 0);
    pl.rec = (uint8_t)on;
    if (on)
        pl.loop = 1;
    else
        pl.countin = 0;
}
void player_stop(void)
{
    player_rec(0);
    for (int i = 0; i < NACT; i++)
        act_off(i);
    pl.on = pl.loop = pl.rec = 0;
    pl.countin = 0;
    pl.next = -1;
}
void player_swapped(int a)
{
#define TO(x) ((x) == a ? a + 1 : (x) == a + 1 ? a : (x))
    pl.scene = (uint8_t)TO(pl.scene);
    pl.next = (int8_t)TO(pl.next);
    for (int i = 0; i < NKEY; i++)
        held[i].scene = (uint8_t)TO(held[i].scene);
    for (int i = 0; i < NSKIP; i++)
        skip[i].scene = (uint8_t)TO(skip[i].scene);
#undef TO
}
void player_goto(int scene)
{
    if (pl.countin) {                                     /* nothing has played yet: go there now */
        pl.scene = (uint8_t)scene;
        pl.moved++;
    } else
        pl.next = (int8_t)(scene == pl.scene ? -1 : scene);
}

static void sound_note(int trk, int pitch, int vel, int len)
{
    int f = -1, soon = 0;
    for (int i = 0; i < NACT; i++) {
        if (!act[i].on) {
            f = i;
            break;
        }
        if (act[i].left < act[soon].left)
            soon = i;
    }
    if (f < 0) {
        act_off(soon);
        f = soon;
    }
    act[f].on = 1;
    act[f].trk = (uint8_t)trk;
    act[f].left = (uint16_t)len;
    act[f].tag = 0x20000u | (tagn++ & 0xFFFFu);
    sound_on(trk, pitch, vel, act[f].tag);
}
void player_preview(int trk, int pitch, int vel)
{
    if (is_kit(S, trk))
        sound_drum(trk, pitch, vel);
    else
        sound_note(trk, pitch, vel, T16 * 2);
}

static void play_note(const note_t *n)
{
    for (int i = 0; i < NSKIP; i++)
        if (skip[i].on && skip[i].scene == n->scene && skip[i].trk == n->trk && skip[i].pitch == n->pitch && skip[i].at == n->at) {
            int fresh = (int32_t)(skip[i].until - pl.clock) >= 0;
            skip[i].on = 0;
            if (fresh)
                return;
        }
    if (is_kit(S, n->trk)) {
        sound_drum(n->trk, n->pitch, n->vel);
        return;
    }
    sound_note(n->trk, n->pitch, n->vel, n->len);
}
/* to the next scene, round again, or back to the first; 0: the song is over */
static int scene_end(void)
{
    int to = pl.scene;
    if (pl.next >= 0 && pl.next < S->nscene)
        to = pl.next;
    else if (!pl.loop && ++pl.rep >= S->scene[pl.scene].repeats)
        to = pl.scene + 1;
    pl.next = -1;
    pl.pos = 0;
    if (to >= S->nscene) {
        if (S->ends)
            return 0;
        to = pl.rep = 0;                                   /* (rep: a song of one scene goes round too) */
    }
    if (to != pl.scene) {
        pl.scene = (uint8_t)to;
        pl.rep = 0;
        pl.moved++;
    }
    return 1;
}
void player_tick(void)
{
    pl.clock++;
    for (int i = 0; i < NACT; i++)
        if (act[i].on && --act[i].left == 0)
            act_off(i);
    if (!pl.on)
        return;
    if (pl.countin) {
        if (pl.countin % PPQ == 0)
            sound_click(pl.countin == BAR);
        pl.countin--;
        return;
    }
    if (pl.pos >= player_scene_ticks() && !scene_end()) {
        player_stop();
        return;
    }
    if (pl.rec && pl.pos % PPQ == 0) {                    /* a click while there are no drums to follow */
        int drums = 0, n;
        for (int t = 0; t < S->ndood; t++)
            if (is_kit(S, t)) {
                song_clip(S, pl.scene, t, &n);
                drums += n;
            }
        if (!drums)
            sound_click(pl.pos % BAR == 0);
    }
    for (int t = 0; t < S->ndood; t++) {
        int n, a = song_clip(S, pl.scene, t, &n), at = pl.pos % cliplen(pl.scene, t);
        for (int i = a; i < a + n && S->note[i].at <= at; i++)
            if (S->note[i].at == at)
                play_note(&S->note[i]);
    }
    pl.pos++;
}

static void keep(const held_t *h, int len)
{
    const int L = cliplen(h->scene, h->trk), q = song_quant_ticks(S->quant);
    if (h->scene >= S->nscene || h->trk >= S->ndood)
        return;
    if (len > L)
        len = L;
    if (len < T16 / 2)
        len = T16 / 2;
    if (!song_add(S, h->scene, h->trk, h->at % L, len, h->pitch, h->vel)) {
        pl.full = 1;
        return;
    }
    pl.edits++;
    if (pl.scene == h->scene) {
        int ahead = (h->at % L - pl.pos % L + L) % L;     /* ticks until the player reaches it */
        if (ahead < q)
            for (int i = 0; i < NSKIP; i++)
                if (!skip[i].on || (int32_t)(skip[i].until - pl.clock) < 0) {
                    skip[i].on = 1;
                    skip[i].scene = h->scene;
                    skip[i].trk = h->trk;
                    skip[i].pitch = h->pitch;
                    skip[i].at = (uint16_t)(h->at % L);
                    skip[i].until = pl.clock + (uint32_t)ahead + 2u;
                    break;
                }
    }
}
void player_key(int k, int on, int pitch, int vel)
{
    held_t *h = &held[k];
    if (on == h->on)
        return;
    if (!on) {
        h->on = 0;
        if (!h->kit)
            sound_off(h->trk, 0x10000u | (uint32_t)k);
        if (h->rec && !h->kit)
            keep(h, (int)(pl.clock - h->t0));
        return;
    }
    h->on = 1;
    h->trk = pl.trk;
    h->pitch = (uint8_t)pitch;
    h->vel = (uint8_t)vel;
    h->t0 = pl.clock;
    h->scene = pl.scene;
    h->rec = 0;
    h->kit = (uint8_t)is_kit(S, pl.trk);
    if (!h->kit)
        sound_on(pl.trk, pitch, vel, 0x10000u | (uint32_t)k);
    else
        sound_drum(pl.trk, pitch, vel);
    if (pl.on && pl.rec && pl.trk < S->ndood && pl.countin <= T16) {           /* (the last sixteenth of the count-in is an early first beat) */
        int q = song_quant_ticks(S->quant), L = cliplen(pl.scene, pl.trk);
        int at = pl.countin ? 0 : pl.pos ? (pl.pos - 1 + q / 2) / q * q : 0;
        if (at >= player_scene_ticks())                   /* early for the next time round */
            at = 0;
        h->at = (uint16_t)(at % L);
        h->rec = 1;
        if (h->kit)
            keep(h, T16);
    }
}
