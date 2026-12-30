/* SPDX-License-Identifier: GPL-3.0-only */
#include "write.h"
#include <string.h>

/* ---- chance: the same seed and place always give the same number, so turning a knob changes only what it is for ---- */
static uint32_t chance(int seed, int a, int b, int c)      /* 0..255 */
{
    uint32_t x = (uint32_t)seed * 0x9E3779B1u ^ (uint32_t)a * 0x85EBCA6Bu ^ (uint32_t)b * 0xC2B2AE35u ^ (uint32_t)c * 0x27D4EB2Fu;
    x ^= x >> 15, x *= 0x2C1B3C6Du, x ^= x >> 12, x *= 0x297A2D39u, x ^= x >> 15;
    return x & 255u;
}
static int spread(uint32_t c, int n) { return (int)(c * (uint32_t)(2 * n + 1) >> 8) - n; }   /* -n..n */

/* ---- key and chords ---- */
static const uint8_t STEP[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
static const char *const PC[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const uint8_t PROG[2][NPROG][4] = {
    {{0, 4, 5, 3}, {0, 5, 3, 4}, {5, 3, 0, 4}, {0, 3, 0, 4}, {0, 3, 4, 3}, {1, 4, 0, 0}, {3, 4, 2, 5}, {0, 2, 3, 4}, {0, 4, 3, 3},
     {3, 0, 4, 5}, {0, 0, 3, 3}, {0, 1, 3, 0}},
    {{0, 5, 2, 6}, {0, 3, 6, 2}, {0, 6, 5, 6}, {0, 5, 3, 4}, {0, 2, 6, 3}, {0, 3, 4, 0}, {0, 6, 5, 4}, {5, 6, 0, 0}, {0, 4, 5, 3},
     {3, 5, 0, 6}, {0, 0, 5, 6}, {0, 3, 0, 3}}};
static int scale_pc(int key, int st) { return ((key - 1) / 2 + STEP[(key - 1) & 1][st % 7]) % 12; }
uint16_t write_scale(int key)
{
    uint16_t m = 0;
    for (int i = 0; i < 7 && key; i++)
        m |= (uint16_t)(1u << scale_pc(key, i));
    return key ? m : 0xFFF;
}
int write_key(const song_t *s)
{
    uint32_t w[12] = {0}, all = 0;
    int best = 20, score = -1;                             /* A minor, if there is nothing to go by */
    if (s->key)
        return s->key;
    for (int i = 0; i < s->nnote; i++) {
        const note_t *q = &s->note[i];
        const uint32_t v = (q->len > BAR ? BAR : q->len) / 6u + 1u;
        if (is_kit(s, q->trk))
            continue;
        w[q->pitch % 12] += v;
        if (q->at == 0)                                    /* a tune's home is often where it starts, the bass most of all */
            w[q->pitch % 12] += s->dood[q->trk].type == D_SQUELCHER ? v * 3 : v / 2;
        all += v;
    }
    for (int k = 1; k <= NKEYS && all; k++) {
        const uint16_t in = write_scale(k);
        int n = 0;
        for (int p = 0; p < 12; p++)
            n += in >> p & 1 ? (int)w[p] * 8 : -(int)w[p] * 8;
        n += (int)(w[scale_pc(k, 0)] * 5 + w[scale_pc(k, 2)] * 2 + w[scale_pc(k, 4)] * 3);
        if (n > score)
            score = n, best = k;
    }
    return best;
}
void write_key_text(int key, char out[12])
{
    int n = 0;
    if (!key) {
        memcpy(out, "auto", 5);
        return;
    }
    for (const char *p = PC[(key - 1) / 2]; *p; p++)
        out[n++] = *p;
    memcpy(out + n, key & 1 ? " major" : " minor", 7);
}
void write_chord_text(const song_t *s, int deg, char out[8])
{
    const int key = write_key(s), r = scale_pc(key, deg), t = (scale_pc(key, deg + 2) - r + 12) % 12, f = (scale_pc(key, deg + 4) - r + 12) % 12;
    int n = 0;
    for (const char *p = PC[r]; *p; p++)
        out[n++] = *p;
    for (const char *p = f == 6 ? "dim" : t == 3 ? "m" : ""; *p; p++)
        out[n++] = *p;
    out[n] = 0;
}
static int leave = -1;                                     /* the clip being written: what was in it does not count */
static int by_hand(const song_t *s, int sc, int t)         /* a clip with a tune or chords that were played or changed by hand */
{
    int n;
    song_clip(s, sc, t, &n);
    return n && t != leave && !is_kit(s, t) && !write_own(s, sc, t);
}
void write_chords(const song_t *s, int sc, uint8_t deg[MAXBARS])
{
    const int key = write_key(s), prog = s->scene[sc].prog;
    int any = 0, first = -1;
    for (int b = 0; b < MAXBARS && !prog; b++) {           /* the chord that best fits what was played by hand in each bar */
        uint32_t w[12] = {0}, all = 0;
        int low = 128, best = -1, score = 0;
        for (int t = 0; t < s->ndood; t++) {
            int n, a = song_clip(s, sc, t, &n);
            const int len = s->scene[sc].bars[t] * BAR, from = b * BAR % len;
            if (!by_hand(s, sc, t))
                continue;
            for (int i = a; i < a + n; i++) {
                const note_t *q = &s->note[i];
                int x = q->at > from ? q->at : from, y = q->at + q->len < from + BAR ? q->at + q->len : from + BAR;
                if (q->at >= len || y <= x + 3)
                    continue;
                w[q->pitch % 12] += (uint32_t)(y - x), all += (uint32_t)(y - x);
                const int real = q->pitch - (s->dood[t].type == D_SQUELCHER ? 24 : 0);
                low = real < low ? real : low;
            }
        }
        for (int d = 0; d < 7 && all; d++) {
            const int p = scale_pc(key, d), t = scale_pc(key, d + 2), f = scale_pc(key, d + 4);
            int v = (int)(w[p] * 5 + w[t] * 4 + w[f] * 4) + (low % 12 == p ? (int)all : 0) + 1;
            v -= (f - p + 12) % 12 == 6 ? (int)all : 0;    /* (a diminished one only if nothing else will do) */
            if (v > score)
                score = v, best = d;
        }
        deg[b] = (uint8_t)(best < 0 ? 255 : best);
        any |= best >= 0;
        first = first < 0 ? best : first;
    }
    for (int b = 0; b < MAXBARS; b++)
        if (prog || !any)
            deg[b] = PROG[(key - 1) & 1][prog ? prog - 1 : 0][b % 4];
        else if (deg[b] == 255)                            /* a bar with nothing in it keeps the chord before */
            deg[b] = b ? deg[b - 1] : (uint8_t)first;
}

/* ---- styles. Sixteen steps a bar. 9 is always played, 8..1 as it gets busier, . never. r is a quick pair ---- */
enum { KICK, SNARE, HAT, OPEN, CLAP, LTOM, HTOM, CONGA, SHAKER };
typedef struct { int8_t drum, vel, bar; char on[17]; } row_t;       /* bar: 0 every one, 1 the odd ones, 2 the even ones */
typedef struct { const char *title; int8_t swing; row_t row[8]; } beat_t;
static const beat_t BEAT[] = {
    {"house", 1, {{KICK, 114, 0, "9...9...9...9..2"}, {CLAP, 98, 0, "....9.......9..."}, {OPEN, 78, 0, "..9...9...9...9."},
                  {HAT, 66, 0, "6..56..56..56.45"}, {CONGA, 74, 0, "...4..3....4..3."}, {SHAKER, 52, 0, "3535353535353535"}}},
    {"techno", 0, {{KICK, 118, 0, "9...9...9...9..."}, {OPEN, 76, 0, "..8...8...8...8."}, {HAT, 64, 0, "5.6.5.6.5.6.5.65"},
                   {CLAP, 88, 0, "....5.......7..."}, {LTOM, 78, 0, "...5..4...5..3.4"}, {SHAKER, 50, 0, "4343434343434343"}}},
    {"hip hop", 5, {{KICK, 114, 1, "9..4..9...5...3."}, {KICK, 114, 2, "9......59.7....."}, {SNARE, 106, 0, "....9..2.2..9..3"},
                    {HAT, 78, 0, "9.9.9.9592959.95"}, {OPEN, 72, 2, "..............6."}, {SHAKER, 50, 0, "..3...3...3...3."}}},
    {"trap", 0, {{KICK, 118, 1, "9......5..9..3.."}, {KICK, 118, 2, "9..5......9..6.."}, {CLAP, 104, 0, "........9......."},
                 {SNARE, 70, 0, "...........2..4."}, {HAT, 74, 0, "969696r69696r69r"}, {OPEN, 70, 0, "......4.......3."}}},
    {"breakbeat", 3, {{KICK, 114, 1, "9.9.......95...."}, {KICK, 114, 2, "9.9.......8..5.."}, {SNARE, 108, 1, "....9..4.4..9..4"},
                      {SNARE, 108, 2, "....9..6.5....9."}, {HAT, 80, 0, "9.9.9.9.9.9.9.9."}, {OPEN, 74, 2, "..........6....."},
                      {SHAKER, 48, 0, ".3.3.3.3.3.3.3.3"}}},
    {"jungle", 0, {{KICK, 114, 0, "9.........9..4.."}, {SNARE, 110, 0, "....9..5.4..9..4"}, {HAT, 74, 0, "9.9696969.969695"},
                   {OPEN, 68, 0, "......4.......4."}, {CONGA, 66, 0, "..3..3....3..3.3"}}},
    {"disco", 0, {{KICK, 114, 0, "9...9...9...9..."}, {SNARE, 102, 0, "....9.......9..3"}, {OPEN, 80, 0, "..9...9...9...9."},
                  {HAT, 70, 0, "97.697.697.697.6"}, {CLAP, 88, 0, "....6.......6..."}, {CONGA, 70, 0, "5..4..5.4.5..4.4"}}},
    {"electro", 0, {{KICK, 116, 1, "9..6..9...6....."}, {KICK, 116, 2, "9..6....9.8..5.."}, {SNARE, 106, 0, "....9.......9..."},
                    {HAT, 72, 0, "9.969.969.969.96"}, {CLAP, 84, 0, "....5..3....5.3."}, {LTOM, 80, 2, "...........4.45."}}},
    {"rock", 0, {{KICK, 114, 0, "9.....6.9.5....."}, {SNARE, 110, 0, "....9..2....9..2"}, {HAT, 82, 0, "9.9.9.9.9.9.9.93"},
                 {OPEN, 78, 2, "..............6."}, {CLAP, 70, 0, "....3.......3..."}}},
    {"reggaeton", 0, {{KICK, 116, 0, "9...9...9...9..."}, {SNARE, 100, 0, "...9..9....9..9."}, {HAT, 70, 0, "7.8.7.8.7.8.7.84"},
                      {CLAP, 80, 0, "...4..5....4..5."}, {CONGA, 70, 0, "..4..3....4..3.."}, {SHAKER, 50, 0, "4343434343434343"}}},
    {"latin", 0, {{KICK, 104, 0, "9..69...9..69..."}, {HTOM, 74, 1, "9..9...9...9...."}, {HTOM, 74, 2, "..9...9..9..9..."},
                  {CONGA, 80, 0, "..7..76...7..765"}, {SHAKER, 58, 0, "9696969696969696"}, {OPEN, 60, 0, "......3.......3."}}},
};
#define NBEAT ((int)(sizeof BEAT / sizeof *BEAT))
/* r the root, o its octave, f the fifth, t the third, s the seventh, a a step from the next bar's root, ? any of them */
typedef struct { const char *title; uint8_t gate, most; char on[17], tone[17]; } bass_t;   /* gate: how much of the time to the next note */
static const bass_t BASS[] = {
    {"long", 98, 16, "9.....4...6...5.", "r.....o...f...a."}, {"eighths", 70, 2, "9.9.9.9.9.9.9.93", "r.r.r.r.r.r.o.aa"},
    {"off beat", 80, 2, "..9..39..39..395", "..r..rr..of..rra"}, {"octaves", 75, 2, "9.9.9.9.9.9.9.93", "r.o.r.o.r.o.r.oa"},
    {"funky", 60, 3, "9..85.7.39..75.6", "r..ro.r.sr..of.a"}, {"dub", 85, 6, "9.....7.8...5.3.", "r.....f.r...t.a."},
    {"walking", 92, 4, "9...9...9...9..3", "r...t...f...a..a"}, {"acid", 55, 1, "9758976797589766", "r?ro?r?rr?or??r?"},
};
#define NBASS ((int)(sizeof BASS / sizeof *BASS))
enum { UP = 1, DOWN, BOUNCE, BROKEN };
typedef struct { const char *title; uint8_t gate, most, arp; char on[17]; } comp_t;
static const comp_t COMP[] = {
    {"pads", 99, 16, 0, "9.............3."}, {"pulse", 60, 4, 0, "9...9...9...9.4."}, {"off beat", 50, 2, 0, "..9...9...9...94"},
    {"stabs", 45, 2, 0, "9..8..6...8.5.4."}, {"push", 90, 8, 0, "9.....8...5...6."}, {"arp up", 70, 2, UP, "9594959495949594"},
    {"arp down", 70, 2, DOWN, "9594959495949594"}, {"arp wave", 70, 2, BOUNCE, "9594959495949594"},
    {"arp mixed", 90, 4, BROKEN, "9594959495949594"},
};
#define NCOMP ((int)(sizeof COMP / sizeof *COMP))
#define NLOW 3                                             /* the first basslines, for doodads that also play chords */
static const char *const LOW[NLOW] = {"bass long", "bass 8ths", "bass off"};
static const uint8_t START[NTYPE] = {0, 1, 7, 0, 0, 2, 8, 5, 0, 0};     /* the style each doodad starts with */

int write_styles(int ty) { return ty == D_THUMPER ? NBEAT : ty == D_SQUELCHER ? NBASS : ty == D_FISTFUL ? BROKEN + 1 : NCOMP + NLOW; }
const char *write_style(int ty, int i)
{
    return ty == D_THUMPER ? BEAT[i].title : ty == D_SQUELCHER ? BASS[i].title : i < NCOMP ? COMP[i].title : LOW[i - NCOMP];
}
int write_style_of(const song_t *s, int sc, int tr)
{
    const int ty = s->dood[tr].type, st = s->scene[sc].part[tr].style;
    return st && st <= write_styles(ty) ? st - 1 : START[ty];
}

/* ---- writing ---- */
#define MOST 1280
static struct { uint16_t at, len; uint8_t pitch, vel; } out[MOST];
static int nout;
static void put(int at, int len, int pitch, int vel)
{
    if (nout < MOST && pitch >= 0 && pitch < 128)
        out[nout].at = (uint16_t)at, out[nout].len = (uint16_t)(len < 6 ? 6 : len), out[nout].pitch = (uint8_t)pitch,
        out[nout++].vel = (uint8_t)(vel < 20 ? 20 : vel > 127 ? 127 : vel);
}
/* is this step played? kind: bars of one kind are the same, so a part repeats as music does */
static int plays(const part_t *p, char c, int lane, int step, int kind)
{
    int d = c == 'r' ? 8 : c - '0';
    if (c == '.')
        return 0;
    if (d < 9)
        d += spread(chance(p->seed, lane, step, 0), 2);
    if (d < 9 && kind)
        d += spread(chance(p->seed, lane, step, kind), (p->varied + 1) / 2);
    return c == '9' || d + p->busy > 9;
}
static int bar_kind(int b, int bars) { return bars < 2 ? 0 : b % 4 == 3 || b == bars - 1 ? 2 : b & 1; }
static void beat(const part_t *p, int st, int bars)
{
    const beat_t *q = &BEAT[st];
    for (int b = 0; b < bars; b++) {
        const int kind = bar_kind(b, bars), roll = kind == 2 && p->varied > 2 ? 16 - (p->varied > 6 ? 6 : 4) : 16;
        uint16_t open = 0;
        for (int r = 0; r < 8 && q->row[r].vel; r++)
            for (int i = 0; i < 16 && q->row[r].drum == OPEN; i++)
                open |= (uint16_t)((q->row[r].bar == 0 || (q->row[r].bar == 2) == (b & 1)) && plays(p, q->row[r].on[i], r, i, kind)) << i;
        for (int r = 0; r < 8 && q->row[r].vel; r++) {
            const row_t *w = &q->row[r];
            if (w->bar && (w->bar == 2) != (b & 1))
                continue;
            for (int i = 0; i < 16; i++) {
                int v = w->vel + spread(chance(p->seed, r, i, 40 + b), 5), at = b * BAR + i * T16 + (i & 1 ? q->swing : 0);
                if (!plays(p, w->on[i], r, i, kind) || (w->drum == HAT && open >> i & 1) || (i >= roll && w->drum != KICK && w->drum != HAT))
                    continue;
                if (w->on[i] < '7')                        /* the extra ones are quieter */
                    v -= w->drum == KICK ? 14 : 26;
                if (w->drum == HAT || w->drum == SHAKER)
                    v -= i & 1 ? 14 : i & 2 ? 4 : 0;
                put(at, T16 - 6, w->drum, v);              /* (short of the clip's end, however late it swings) */
                if (w->on[i] == 'r' && p->busy > 3)
                    put(at + T16 / 2, T16 / 2 - 6, w->drum, v - 14);
            }
        }
        for (int i = roll; i < 16; i++) {                  /* a fill at the end of the fourth bar */
            const int c = (int)chance(p->seed, 90, i, 0), lead = (int)chance(p->seed, 91, 0, 0) >> 6;
            static const uint8_t D[4][3] = {{SNARE, SNARE, SNARE}, {HTOM, HTOM, LTOM}, {SNARE, HTOM, LTOM}, {CLAP, SNARE, SNARE}};
            if (i == roll || i == 14 || c < 60 + p->varied * 16)
                put(b * BAR + i * T16, T16, D[lead][(i - roll) * 3 / (16 - roll)], 72 + (i - roll) * 36 / (16 - roll) + (i & 1 ? -8 : 0));
        }
    }
}
static int near(int pc, int low) { return low + ((pc - low) % 12 + 12) % 12; }      /* the note of that pitch at or above low */
static void bassline(const part_t *p, const bass_t *q, int bars, int key, const uint8_t *deg, int low, int acid)
{
    int at[16 * MAXBARS], pitch[16 * MAXBARS], vel[16 * MAXBARS], n = 0;
    for (int b = 0; b < bars; b++) {
        const int kind = bar_kind(b, bars), d = deg[b], root = near(scale_pc(key, d), low);
        const int next = near(scale_pc(key, deg[(b + 1) % bars]), low);
        for (int i = 0; i < 16; i++) {
            char c = q->tone[i];
            int m = root;
            if (!plays(p, q->on[i], 0, i, kind))
                continue;
            if (c == '?')
                c = "rrotfsor"[chance(p->seed, 2, i, kind == 2 ? 2 : 0) >> 5];
            else if (i && c != 'a' && (int)chance(p->seed, 3, i, kind) < p->varied * 9)
                c = "ofto"[chance(p->seed, 4, i, kind) >> 6];
            if (c == 'o')
                m = root + 12;
            else if (c == 't' || c == 'f' || c == 's')
                m = near(scale_pc(key, d + (c == 't' ? 2 : c == 'f' ? 4 : 6)), root);
            else if (c == 'a') {                           /* the scale's note just above or below where it is going */
                const uint16_t in = write_scale(key);
                const int by = chance(p->seed, 5, b, 0) < 128 ? 1 : -1;
                for (m = next + by; !(in >> (m % 12) & 1); m += by)
                    ;
            }
            at[n] = b * 16 + i, pitch[n] = m;
            vel[n++] = acid ? (chance(p->seed, 6, i, 0) < 70 ? 122 : 88) : (i % 4 ? 88 : 102) + spread(chance(p->seed, 6, i, b), 5);
        }
    }
    for (int i = 0; i < n; i++) {
        int gap = (i + 1 < n ? at[i + 1] : bars * 16 + (n ? at[0] : 0)) - at[i], len = (gap < q->most ? gap : q->most) * T16 * q->gate / 100;
        if (acid && gap == 1 && chance(p->seed, 7, at[i] % 16, 0) < 75)
            len = T16 + 6;                                 /* held into the next note, which slides */
        if (at[i] * T16 + len > bars * BAR)
            len = bars * BAR - at[i] * T16;
        put(at[i] * T16, len, pitch[i], vel[i]);
    }
}
static void chords(const part_t *p, const comp_t *q, int bars, int key, const uint8_t *deg, int one)
{
    const int low = (one ? 48 : q->arp ? 58 : 54) + (int)(chance(p->seed, 10, 0, 0) >> 6), seven = !one && p->varied > 5;
    int count = 0;
    for (int b = 0; b < bars; b++) {
        const int kind = bar_kind(b, bars);
        int tone[8], n = 0;
        for (int k = 0; k < (one ? 1 : seven ? 4 : 3); k++) {      /* all within an octave, so chords move by small steps */
            int m = near(scale_pc(key, deg[b] + k * 2), low), j = n++;
            for (; j > 0 && tone[j - 1] > m; j--)
                tone[j] = tone[j - 1];
            tone[j] = m;
        }
        if (q->arp && p->varied > 3)                       /* over more than an octave */
            for (int k = 0, had = n; k < had && n < (p->varied > 7 ? 7 : had + 1); k++)
                tone[n++] = tone[k] + 12;
        if (q->arp && !(b % 4))
            count = 0;
        for (int i = 0; i < 16; i++) {
            int to = i + 1, vel = (i % 4 ? 80 : 92) + spread(chance(p->seed, 11, i, b), 5);
            if (!plays(p, q->on[i], 9, i, kind))
                continue;
            while (to < 16 && !plays(p, q->on[to], 9, to, kind))
                to++;
            const int len = (to - i < q->most ? to - i : q->most) * T16 * q->gate / 100, at = b * BAR + i * T16;
            if (!q->arp) {
                for (int k = 0; k < n; k++)
                    put(at, len, tone[k], vel - (k && k < n - 1 ? 6 : 0));
                continue;
            }
            const int turn = n > 1 ? 2 * n - 2 : 1, c = count++;
            const int k = q->arp == UP ? c % n : q->arp == DOWN ? n - 1 - c % n : q->arp == BOUNCE ? (c % turn < n ? c % turn : turn - c % turn)
                        : (int)(chance(p->seed, 12, c % 8, 0) * (uint32_t)n >> 8);
            put(at, len, tone[k], vel);
        }
    }
}
static uint16_t sum(const song_t *s, int sc, int tr)       /* a clip's notes and length in one number */
{
    int n, a = song_clip(s, sc, tr, &n);
    uint32_t x = 2166136261u ^ s->scene[sc].bars[tr];
    for (int i = a; i < a + n; i++) {
        const note_t *q = &s->note[i];
        x = (x ^ ((uint32_t)q->at << 16 | q->len)) * 16777619u;
        x = (x ^ ((uint32_t)q->pitch << 8 | q->vel)) * 16777619u;
        x ^= x >> 13;
    }
    return (uint16_t)(x ^ x >> 16);
}
int write_own(const song_t *s, int sc, int tr)
{
    const part_t *p = &s->scene[sc].part[tr];
    int n;
    song_clip(s, sc, tr, &n);
    return n && p->seed && p->sum == sum(s, sc, tr);
}
void write_stamp(song_t *s, int sc, int tr) { s->scene[sc].part[tr].sum = sum(s, sc, tr); }
int write_again(song_t *s, int sc, int tr)
{
    int ok = 1;
    for (int i = sc < 0 ? 0 : sc; i < (sc < 0 ? s->nscene : sc + 1); i++)
        for (int t = tr < 0 ? 0 : tr; t < (tr < 0 ? s->ndood : tr + 1); t++)
            if ((tr >= 0 || !is_kit(s, t)) && write_own(s, i, t))
                ok &= write_part(s, i, t);
    return ok;
}
int write_part(song_t *s, int sc, int tr)
{
    part_t *p = &s->scene[sc].part[tr];
    const int ty = s->dood[tr].type, st = write_style_of(s, sc, tr), own = write_own(s, sc, tr);
    int key, hand = 0, had, bars = s->scene[sc].bars[tr];
    uint8_t deg[MAXBARS];
    song_clip(s, sc, tr, &had);
    if (bars < 4 && (!had || (ty != D_THUMPER && !own)))   /* room for the scene's four chords */
        bars = 4;
    leave = tr;
    for (int t = 0; t < s->ndood; t++)
        hand |= by_hand(s, sc, t);
    if (ty != D_THUMPER) {                                 /* from here on they stay, whatever is written or changed */
        s->key = (uint8_t)write_key(s);
        if (!s->scene[sc].prog && !hand)
            s->scene[sc].prog = 1;
    }
    key = write_key(s);
    write_chords(s, sc, deg);
    leave = -1;
    nout = 0;
    if (ty == D_THUMPER)
        beat(p, st, bars);
    else if (ty == D_SQUELCHER)
        bassline(p, &BASS[st], bars, key, deg, 50, !strcmp(BASS[st].title, "acid"));     /* (it sounds two octaves down) */
    else if (st >= NCOMP)
        bassline(p, &BASS[st - NCOMP], bars, key, deg, 33, 0);
    else
        chords(p, &COMP[st], bars, key, deg, ty == D_FISTFUL);
    if (s->nnote - had + nout > NNOTE)
        return 0;
    song_clear(s, sc, tr);
    s->scene[sc].bars[tr] = (uint8_t)bars;
    for (int i = 0; i < nout; i++)
        song_add(s, sc, tr, out[i].at, out[i].len, out[i].pitch, out[i].vel);
    p->seed = p->seed ? p->seed : 1;
    write_stamp(s, sc, tr);
    return 1;
}
