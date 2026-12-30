/* SPDX-License-Identifier: GPL-3.0-only */
#include "song.h"
#include <string.h>

const char *const TITLE[NTITLE] = {"Scene", "Intro", "Verse", "Chorus", "Bridge", "Break", "Build", "Drop", "Outro"};

static void scene_init(const song_t *s, scene_t *c)
{
    for (int t = 0; t < MAXD; t++)
        c->bars[t] = t < s->ndood && is_kit(s, t) ? 1 : 4;
    c->repeats = 1;
    c->title = 0;
    c->prog = c->spare = 0;
    for (int t = 0; t < MAXD; t++)
        c->part[t] = (part_t){0, 5, 4, 0, 0};
}
void dood_init(dood_t *d, int type)
{
    memset(d, 255, sizeof *d);
    d->type = (uint8_t)type;
    d->preset = 0;
    d->level = 100;
    d->mix = 0;
}
void song_new(song_t *s)
{
    memset(s, 0, sizeof *s);
    s->magic = SONG_MAGIC3;
    s->tempo = 1100;
    s->nscene = 1;
    s->ndood = 4;
    for (int t = 0; t < MAXD; t++)
        dood_init(&s->dood[t], t < 4 ? t : D_THUMPER);
    for (int i = 0; i < NSCENE; i++)
        scene_init(s, &s->scene[i]);
}
/* the first layout: Thumper, Squelcher, Tinkler and Stacker, a page of knobs each */
typedef struct {
    uint32_t magic;
    uint16_t tempo;
    uint8_t nscene, quant;
    struct { uint8_t preset, level, knob[4]; } dood[4];
    struct { uint8_t bars[4], repeats, title; } scene[NSCENE];
    uint16_t nnote, spare;
    note_t note[NNOTE];
} song1_t;
/* the second: no key, chords or written parts */
typedef struct {
    uint32_t magic;
    uint16_t tempo;
    uint8_t nscene, quant, ndood, word[2], colour;
    dood_t dood[MAXD];
    struct { uint8_t bars[MAXD], repeats, title; } scene[NSCENE];
    uint16_t nnote, made;
    note_t note[NNOTE];
} song2_t;
uint32_t song_size(uint32_t magic)
{
    return magic == SONG_MAGIC ? sizeof(song1_t) : magic == SONG_MAGIC2 ? sizeof(song2_t) : magic == SONG_MAGIC3 ? sizeof(song_t) : 0;
}
static int load2(song_t *s, const song2_t *o)
{
    if (o->nscene > NSCENE || o->nnote > NNOTE || o->ndood > MAXD)
        return 0;
    song_new(s);
    s->tempo = o->tempo, s->nscene = o->nscene, s->quant = o->quant, s->ndood = o->ndood;
    memcpy(s->word, o->word, sizeof s->word);
    s->colour = o->colour, s->nnote = o->nnote, s->made = o->made;
    memcpy(s->dood, o->dood, sizeof s->dood);
    memcpy(s->note, o->note, sizeof s->note);
    for (int i = 0; i < NSCENE; i++) {
        memcpy(s->scene[i].bars, o->scene[i].bars, MAXD);
        s->scene[i].repeats = o->scene[i].repeats;
        s->scene[i].title = o->scene[i].title;
    }
    return song_valid(s);
}
int song_load(song_t *s, const void *from, uint32_t n)
{
    const song1_t *o = from;
    if (n == sizeof(song2_t) && o->magic == SONG_MAGIC2)
        return load2(s, from);
    if (n == sizeof *s) {
        memcpy(s, from, n);
        return song_valid(s);
    }
    if (n != sizeof *o || o->magic != SONG_MAGIC || o->nscene > NSCENE || o->nnote > NNOTE)
        return 0;
    song_new(s);
    s->tempo = o->tempo;
    s->quant = o->quant;
    s->nscene = o->nscene;
    s->nnote = o->nnote;
    memcpy(s->note, o->note, sizeof s->note);
    for (int t = 0; t < 4; t++) {
        s->dood[t].preset = o->dood[t].preset;
        s->dood[t].level = o->dood[t].level;
        memcpy(s->dood[t].knob, o->dood[t].knob, 4);
    }
    for (int i = 0; i < NSCENE; i++) {
        memcpy(s->scene[i].bars, o->scene[i].bars, 4);
        s->scene[i].repeats = o->scene[i].repeats;
        s->scene[i].title = o->scene[i].title;
    }
    return song_valid(s);
}
static uint32_t key(const note_t *n)
{
    return (uint32_t)n->scene << 24 | (uint32_t)n->trk << 20 | n->at;
}
int song_valid(const song_t *s)
{
    if (s->magic != SONG_MAGIC3 || s->key > 24 || s->ndood < 1 || s->ndood > MAXD || s->nscene < 1 || s->nscene > NSCENE || s->nnote > NNOTE || s->tempo < 400 ||
        s->tempo > 2400 || s->quant >= NQ)
        return 0;
    for (int t = 0; t < s->ndood; t++)                     /* (the knobs are held to their ranges as they are loaded) */
        if (s->dood[t].level > 127 || s->dood[t].type >= NTYPE)
            return 0;
    for (int i = 0; i < NSCENE; i++) {
        if (s->scene[i].repeats < 1 || s->scene[i].repeats > 16 || s->scene[i].title >= NTITLE || s->scene[i].prog > 12)
            return 0;
        for (int t = 0; t < s->ndood; t++)
            if (s->scene[i].bars[t] < 1 || s->scene[i].bars[t] > MAXBARS)
                return 0;
    }
    for (int i = 0; i < s->nnote; i++) {
        const note_t *n = &s->note[i];
        if (n->scene >= s->nscene || n->trk >= s->ndood || n->at >= MAXBARS * BAR || !n->len || n->len > MAXBARS * BAR ||
            n->pitch > (is_kit(s, n->trk) ? 10 : 127) || !n->vel || n->vel > 127 || (i && key(n) < key(n - 1)))
            return 0;
    }
    return 1;
}
static int lower(const song_t *s, uint32_t k)
{
    int a = 0, b = s->nnote;
    while (a < b) {
        int m = (a + b) / 2;
        if (key(&s->note[m]) < k)
            a = m + 1;
        else
            b = m;
    }
    return a;
}
int song_clip(const song_t *s, int sc, int tr, int *n)
{
    uint32_t k = (uint32_t)sc << 24 | (uint32_t)tr << 20;
    int a = lower(s, k);
    *n = lower(s, k + (1u << 20)) - a;
    return a;
}
int song_add(song_t *s, int sc, int tr, int at, int len, int pitch, int vel)
{
    note_t n = {(uint16_t)at, (uint16_t)len, (uint8_t)pitch, (uint8_t)vel, (uint8_t)sc, (uint8_t)tr};
    int i = lower(s, key(&n));
    for (int j = i; j < s->nnote && key(&s->note[j]) == key(&n); j++)
        if (s->note[j].pitch == pitch) {
            s->note[j] = n;
            return 1;
        }
    if (s->nnote >= NNOTE)
        return 0;
    memmove(&s->note[i + 1], &s->note[i], (size_t)(s->nnote - i) * sizeof n);
    s->note[i] = n;
    s->nnote++;
    return 1;
}
static void cut(song_t *s, int a, int n)
{
    memmove(&s->note[a], &s->note[a + n], (size_t)(s->nnote - a - n) * sizeof(note_t));
    s->nnote = (uint16_t)(s->nnote - n);
}
void song_cut(song_t *s, int i) { cut(s, i, 1); }
int song_find(const song_t *s, int sc, int tr, int at, int pitch)
{
    int n, a = song_clip(s, sc, tr, &n);
    for (int i = a; i < a + n; i++)
        if (s->note[i].at == at && s->note[i].pitch == pitch)
            return i;
    return -1;
}
int song_change(song_t *s, int i, int at, int pitch)
{
    note_t n = s->note[i];
    if (song_find(s, n.scene, n.trk, at, pitch) >= 0)
        return 0;
    cut(s, i, 1);
    return song_add(s, n.scene, n.trk, at, n.len, pitch, n.vel);
}
void song_clear(song_t *s, int sc, int tr)
{
    int n, a = song_clip(s, sc, tr, &n);
    cut(s, a, n);
}
int song_copy_clip(song_t *s, int sc, int tr, int to_sc, int to_tr)
{
    int n, had;
    song_clip(s, sc, tr, &n);
    song_clip(s, to_sc, to_tr, &had);
    if ((sc == to_sc && tr == to_tr) || is_kit(s, tr) != is_kit(s, to_tr) || s->nnote - had + n > NNOTE)
        return 0;
    song_clear(s, to_sc, to_tr);
    for (int i = 0; i < n; i++) {                          /* (the notes move up as others join before them) */
        int k;
        note_t q = s->note[song_clip(s, sc, tr, &k) + i];
        song_add(s, to_sc, to_tr, q.at, q.len, q.pitch, q.vel);
    }
    s->scene[to_sc].bars[to_tr] = s->scene[sc].bars[tr];
    s->scene[to_sc].part[to_tr] = s->scene[sc].part[tr];
    if (s->dood[tr].type != s->dood[to_tr].type)           /* (its styles are not the other's) */
        s->scene[to_sc].part[to_tr].style = s->scene[to_sc].part[to_tr].seed = 0;
    return 1;
}
int song_repeat(song_t *s, int sc, int tr, int from, int to)
{
    int n, k = 0, more = 0, a = song_clip(s, sc, tr, &n);
    while (k < n && s->note[a + k].at < from * BAR)
        k++;
    for (int i = a; i < a + k; i++)
        for (int at = s->note[i].at + from * BAR; at < to * BAR; at += from * BAR)
            more++;
    if (s->nnote + more > NNOTE)
        return 0;
    for (int i = 0; i < k; i++) {                          /* (the new ones go after these) */
        const note_t q = s->note[a + i];
        for (int at = q.at + from * BAR; at < to * BAR; at += from * BAR)
            song_add(s, sc, tr, at, q.len, q.pitch, q.vel);
    }
    return 1;
}
static int scene_notes(const song_t *s, int sc, int *n)
{
    int a = lower(s, (uint32_t)sc << 24);
    *n = lower(s, (uint32_t)(sc + 1) << 24) - a;
    return a;
}
static void turn_round(note_t *n, int k)
{
    for (int i = 0; i < k / 2; i++) {
        note_t t = n[i];
        n[i] = n[k - 1 - i];
        n[k - 1 - i] = t;
    }
}
void song_swap_scene(song_t *s, int sc)
{
    int n, m, a = scene_notes(s, sc, &n);
    scene_t t = s->scene[sc];
    scene_notes(s, sc + 1, &m);
    s->scene[sc] = s->scene[sc + 1];
    s->scene[sc + 1] = t;
    for (int i = a; i < a + n + m; i++)
        s->note[i].scene = (uint8_t)(i < a + n ? sc + 1 : sc);
    turn_round(&s->note[a], n);                            /* each in its new order, in place */
    turn_round(&s->note[a + n], m);
    turn_round(&s->note[a], n + m);
}
int song_copy_scene(song_t *s, int sc)
{
    int n, a = scene_notes(s, sc, &n), to = s->nscene;
    if (to >= NSCENE || s->nnote + n > NNOTE)
        return -1;
    s->scene[to] = s->scene[sc];
    for (int i = 0; i < n; i++) {
        note_t c = s->note[a + i];
        c.scene = (uint8_t)to;
        s->note[s->nnote++] = c;                  /* the new scene is the last, so the list stays sorted */
    }
    s->nscene++;
    return to;
}
int song_add_scene(song_t *s)
{
    if (s->nscene >= NSCENE)
        return -1;
    scene_init(s, &s->scene[s->nscene]);
    memcpy(s->scene[s->nscene].bars, s->scene[s->nscene - 1].bars, MAXD);
    for (int t = 0; t < MAXD; t++) {                       /* the writer's knobs stay where they were */
        s->scene[s->nscene].part[t] = s->scene[s->nscene - 1].part[t];
        s->scene[s->nscene].part[t].seed = 0;
    }
    return s->nscene++;
}
int song_add_dood(song_t *s)
{
    if (s->ndood >= MAXD)
        return 0;
    for (int i = 0; i < NSCENE; i++) {
        s->scene[i].bars[s->ndood] = is_kit(s, s->ndood) ? 1 : 4;
        s->scene[i].part[s->ndood] = (part_t){0, 5, 4, 0, 0};
    }
    s->ndood++;
    return 1;
}
int song_remove_dood(song_t *s, int tr)
{
    int n = 0;
    if (s->ndood < 2)
        return 0;
    for (int i = 0; i < s->nnote; i++)
        if (s->note[i].trk != tr) {
            note_t q = s->note[i];
            q.trk = (uint8_t)(q.trk - (q.trk > tr));
            s->note[n++] = q;
        }
    s->nnote = (uint16_t)n;
    for (int i = 0; i < NSCENE; i++) {
        memmove(&s->scene[i].bars[tr], &s->scene[i].bars[tr + 1], (size_t)(MAXD - 1 - tr));
        memmove(&s->scene[i].part[tr], &s->scene[i].part[tr + 1], (size_t)(MAXD - 1 - tr) * sizeof(part_t));
    }
    memmove(&s->dood[tr], &s->dood[tr + 1], (size_t)(MAXD - 1 - tr) * sizeof(dood_t));
    dood_init(&s->dood[--s->ndood], D_THUMPER);
    return 1;
}
int song_remove_scene(song_t *s, int sc)
{
    int n, a;
    if (s->nscene < 2)
        return 0;
    a = scene_notes(s, sc, &n);
    cut(s, a, n);
    for (int i = a; i < s->nnote; i++)
        s->note[i].scene--;
    for (int i = sc; i + 1 < s->nscene; i++)
        s->scene[i] = s->scene[i + 1];
    s->nscene--;
    scene_init(s, &s->scene[s->nscene]);
    return 1;
}
int song_scene_empty(const song_t *s, int sc)
{
    int n;
    scene_notes(s, sc, &n);
    return !n;
}
int song_scene_bars(const song_t *s, int sc, int rec_trk)
{
    int most = 0, any = 1, n;
    for (int t = 0; t < s->ndood; t++) {
        int b = s->scene[sc].bars[t];
        if (b > any)
            any = b;
        song_clip(s, sc, t, &n);
        if ((n || t == rec_trk) && b > most)
            most = b;
    }
    return most ? most : any;
}
int song_quant_ticks(int q)
{
    return q == Q_16 ? T16 : q == Q_8 ? T16 * 2 : q == Q_8T ? PPQ / 3 : 1;
}
static char *num(char *p, int v)
{
    if (v >= 10)
        *p++ = (char)('0' + v / 10);
    *p++ = (char)('0' + v % 10);
    return p;
}
void song_scene_title(const song_t *s, int sc, char out[16])
{
    int ti = s->scene[sc].title, nth = 1;
    char *p = out;
    for (const char *t = TITLE[ti]; *t;)
        *p++ = *t++;
    for (int i = 0; i < sc; i++)
        nth += s->scene[i].title == ti;
    if (!ti || nth > 1) {
        *p++ = ' ';
        p = num(p, ti ? nth : sc + 1);
    }
    *p = 0;
}

/* a short song to try the player with */
static void put16(song_t *s, int sc, int tr, int step, int len, int pitch, int vel)
{
    song_add(s, sc, tr, step * T16, len * T16 - (tr == 1 ? 0 : 3), pitch, vel);
}
void song_demo(song_t *s)
{
    static const uint8_t root[4] = {57, 53, 60, 55};
    static const uint8_t chord[4][3] = {{57, 60, 64}, {57, 60, 65}, {55, 60, 64}, {55, 59, 62}};
    static const uint8_t tune[][3] = {{0, 76, 4}, {4, 74, 2}, {6, 72, 6}, {14, 69, 2}, {16, 72, 4}, {20, 69, 8},
                                      {32, 79, 4}, {36, 76, 4}, {40, 74, 6}, {48, 74, 4}, {52, 71, 4}, {56, 67, 8}};
    static const uint8_t bstep[6] = {0, 3, 6, 8, 10, 14}, badd[6] = {0, 0, 12, 0, 7, 12};
    song_new(s);
    s->nscene = 5;
    static const uint8_t ti[5] = {1, 2, 3, 2, 8};
    for (int sc = 0; sc < 5; sc++) {
        int full = sc == 2;
        s->scene[sc].title = ti[sc];
        if (sc >= 1 && sc <= 3) {
            for (int i = 0; i < 16; i += 4)
                put16(s, sc, 0, i, 1, 0, 110);
            put16(s, sc, 0, 4, 1, full ? 4 : 1, 100);
            put16(s, sc, 0, 12, 1, full ? 4 : 1, 100);
            for (int i = 2; i < 16; i += full ? 2 : 4)
                put16(s, sc, 0, i, 1, 2, i % 4 ? 90 : 60);
            if (full)
                put16(s, sc, 0, 14, 1, 3, 80);
        }
        for (int b = 0; b < 4; b++) {
            if (sc)
                for (int i = 0; i < 6; i++)
                    if (full || !(i & 1))
                        put16(s, sc, 1, b * 16 + bstep[i], i == 2 ? 3 : 2, root[b] + badd[i], i == 0 ? 120 : 90);
            for (int k = 0; k < 3; k++) {
                if (sc != 2)
                    put16(s, sc, 3, b * 16, 15, chord[b][k], 80);
                else
                    for (int i = 0; i < 3; i++)
                        put16(s, sc, 3, b * 16 + i * 6, i < 2 ? 4 : 3, chord[b][k], 95);
            }
        }
        if (sc == 2 || sc == 0 || sc == 3)
            for (unsigned i = 0; i < sizeof tune / 3; i++)
                if (sc == 2 || (sc == 0 ? tune[i][0] >= 32 : tune[i][0] < 32))
                    put16(s, sc, 2, tune[i][0], tune[i][2], tune[i][1], 90);
    }
    s->scene[2].repeats = 2;
}
