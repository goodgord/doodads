/* SPDX-License-Identifier: GPL-3.0-only */
#include "shelf.h"
#include "app.h"
#include <string.h>
#define NWORD 32
#define NCOLOUR 10
static const char *const WORD[2][NWORD] = {
    {"Wobbly", "Sneaky", "Cosmic", "Soggy", "Turbo", "Sleepy", "Fuzzy", "Electric", "Grumpy", "Golden", "Midnight", "Jolly", "Wonky",
     "Velvet", "Rusty", "Giggly", "Stormy", "Crispy", "Lazy", "Neon", "Dizzy", "Salty", "Secret", "Bouncy", "Frosty", "Mighty",
     "Spooky", "Sunny", "Tiny", "Royal", "Zesty", "Lunar"},
    {"Otter", "Biscuit", "Rocket", "Pickle", "Wombat", "Noodle", "Thunder", "Penguin", "Disco", "Pancake", "Robot", "Badger", "Comet",
     "Waffle", "Lizard", "Trumpet", "Moon", "Yeti", "Custard", "Falcon", "Socks", "Jungle", "Dragon", "Toaster", "Goose", "Magnet",
     "Kraken", "River", "Muffin", "Parade", "Planet", "Gibbon"}};
int shelf_cur;
static tape_t tape[NSONG];
#define other app_spare.song                               /* a song on its way past the deck */
static int gone_slot = -1;
static uint32_t dice = 1;
#define SPARE 4                                            /* sectors kept free when a song is added: enough to write any song again */
#define S (&app_song)

static uint32_t roll(void)
{
    dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
    return dice;
}
static void look_at(int slot, const song_t *s)             /* what its tape says */
{
    tape_t *t = &tape[slot];
    uint32_t beats = 0;
    t->used = 1;
    for (int k = 0; k < 2; k++)
        t->word[k] = s->word[k] % NWORD;
    t->colour = s->colour % NCOLOUR;
    t->made = s->made;
    t->ends = s->ends;
    t->tempo = s->tempo;
    t->nscene = s->nscene;
    t->ndood = s->ndood;
    for (int i = 0; i < s->ndood; i++)
        t->type[i] = s->dood[i].type;
    for (int i = 0; i < s->nscene; i++)
        beats += (uint32_t)song_scene_bars(s, i, -1) * s->scene[i].repeats * 4u;
    t->secs = (uint16_t)(s->nnote ? beats * 600u / s->tempo : 0);
}
static int sectors(int slot)
{
    const int n = store_size(slot);
    return n ? (int)SECTORS(n) : 0;
}
int shelf_room(void)                                       /* (the one removed last gives way to any other) */
{
    int n = NSECTOR;
    for (int i = 0; i < NSONG; i++)
        n -= sectors(i);
    return n;
}
static int read(int slot, song_t *to)
{
    uint32_t n;
    const uint8_t *b = store_look(slot, &n);
    return b && song_load(to, b, n);
}
static int write(int slot, const song_t *s, int left)      /* left: sectors to be free afterwards. 0: no room, -1: it failed */
{
    const uint32_t n = song_pack(s, 0);
    const int need = (int)SECTORS(n), room = shelf_room();
    if (need + left > room + sectors(slot))
        return 0;
    if (need > room - sectors(NSONG))
        store_remove(NSONG), gone_slot = -1;
    store_begin(slot, n), song_pack(s, store_put);
    return store_end() ? 1 : -1;
}
static int spare(void)
{
    for (int i = 0; i < NSONG; i++)
        if (!tape[i].used)
            return i;
    return -1;
}
static void label(song_t *s)                               /* a title no other tape has, and the next number */
{
    uint16_t made = 0;
    for (int i = 0; i < NSONG; i++)
        if (tape[i].used && tape[i].made > made)
            made = tape[i].made;
    s->made = (uint16_t)(made + 1);
    for (int go = 0; go < 50; go++) {
        int taken = 0;
        s->word[0] = (uint8_t)(roll() >> 8) % NWORD;
        s->word[1] = (uint8_t)(roll() >> 8) % NWORD;
        for (int i = 0; i < NSONG; i++)                    /* (not one word the same, if it can be helped) */
            taken |= tape[i].used && (go < 25 ? tape[i].word[0] == s->word[0] || tape[i].word[1] == s->word[1]
                                              : tape[i].word[0] == s->word[0] && tape[i].word[1] == s->word[1]);
        if (!taken)
            break;
    }
    s->colour = (uint8_t)(s->made % NCOLOUR);
}
int shelf_count(void)
{
    int n = 0;
    for (int i = 0; i < NSONG; i++)
        n += tape[i].used;
    return n;
}
int shelf_index(int slot)                                  /* how many are older */
{
    int n = 0;
    for (int i = 0; i < NSONG; i++)
        n += tape[i].used && (tape[i].made < tape[slot].made || (tape[i].made == tape[slot].made && i < slot));
    return n;
}
int shelf_slot(int at)
{
    for (int i = 0; i < NSONG; i++)
        if (tape[i].used && shelf_index(i) == at)
            return i;
    return -1;
}
const tape_t *shelf_tape(int slot)
{
    if (slot == shelf_cur)
        look_at(slot, S);
    return &tape[slot];
}
void shelf_title(int slot, char out[24])                   /* "Wobbly Otter", then "Wobbly Otter 2" */
{
    const tape_t *t = &tape[slot];
    int n = 0, nth = 1;
    for (int k = 0; k < 2; k++) {
        for (const char *w = WORD[k][t->word[k]]; *w; w++)
            out[n++] = *w;
        out[n++] = ' ';
    }
    for (int i = 0; i < NSONG; i++)
        nth += tape[i].used && tape[i].word[0] == t->word[0] && tape[i].word[1] == t->word[1] && shelf_index(i) < shelf_index(slot);
    if (nth > 9)
        out[n++] = (char)('0' + nth / 10);
    if (nth > 1)
        out[n++] = (char)('0' + nth % 10);
    else
        n--;
    out[n] = 0;
}
int shelf_keep(void)
{
    look_at(shelf_cur, S);
    return write(shelf_cur, S, 0);
}
/* the song in the deck leaves it. One never written has nothing in it, and is gone */
static void leave(void)
{
    if (tape[shelf_cur].used && !sectors(shelf_cur))
        tape[shelf_cur].used = 0;
}
int shelf_open(int slot)
{
    if (slot < 0 || slot >= NSONG || !read(slot, &other))
        return 0;
    leave();
    *S = other;
    shelf_cur = slot;
    look_at(slot, S);
    return 1;
}
int shelf_new(void)
{
    int at;
    if (shelf_room() <= SPARE)
        return 0;
    leave();
    at = spare();
    if (at < 0)
        return 0;
    song_new(S);
    label(S);
    shelf_cur = at;
    look_at(at, S);
    return 1;
}
void shelf_boot(uint32_t seed)
{
    dice = seed * 2654435761u | 1u;
    for (int i = 0; i < 8; i++)
        roll();
    gone_slot = -1;
    memset(tape, 0, sizeof tape);
    for (int i = 0; i < NSONG; i++)
        if (read(i, &other))
            look_at(i, &other);
    shelf_cur = 0;
    if (!shelf_new())
        shelf_open(shelf_slot(shelf_count() - 1));
}
int shelf_copy(int slot)
{
    int at = spare();
    uint8_t w0, w1, c;
    if (at < 0)
        return 0;
    if (slot == shelf_cur)
        other = *S;
    else if (!read(slot, &other))
        return 0;
    w0 = other.word[0], w1 = other.word[1], c = other.colour;
    label(&other);
    other.word[0] = w0, other.word[1] = w1, other.colour = c;
    if (write(at, &other, SPARE) <= 0)
        return 0;
    look_at(at, &other);
    return at + 1;
}
int shelf_add(const void *bytes, uint32_t n, int at)
{
    if (at < 0)
        at = spare();
    if (at < 0 || at >= NSONG || tape[at].used || !song_load(&other, bytes, n))
        return 0;
    {                                                      /* it goes last. One from before there were titles gets one */
        const int titled = other.made;
        const uint8_t w0 = other.word[0], w1 = other.word[1], c = other.colour;
        label(&other);
        if (titled)
            other.word[0] = w0, other.word[1] = w1, other.colour = c;
    }
    if (write(at, &other, SPARE) <= 0)
        return 0;
    look_at(at, &other);
    return at + 1;
}
int shelf_remove(int slot)
{
    const int at = shelf_index(slot);
    if (!tape[slot].used)
        return 0;
    if (slot == shelf_cur)
        shelf_keep();
    gone_slot = sectors(slot) ? slot : -1;
    store_move(slot, NSONG);
    tape[slot].used = 0;
    if (slot == shelf_cur) {
        const int n = shelf_count();
        if (!n || !shelf_open(shelf_slot(at < n ? at : n - 1)))
            shelf_new();
    }
    return 1;
}
int shelf_unremove(void)
{
    int at = gone_slot;
    if (at < 0)
        return 0;
    if (tape[at].used)
        at = spare();
    if (at < 0 || !read(NSONG, &other))
        return 0;
    if (!store_move(NSONG, at))
        return 0;
    look_at(at, &other);
    gone_slot = -1;
    return at + 1;
}
void shelf_turn(int slot, int k, int n)
{
    song_t *s = slot == shelf_cur ? S : &other;
    uint8_t *v = k < 2 ? &s->word[k] : &s->colour;
    const int m = k < 2 ? NWORD : NCOLOUR;
    if (s == &other && !read(slot, s))
        return;
    if (k == 3)
        s->ends = n > 0;
    else
        *v = (uint8_t)(((*v % m + n) % m + m) % m);            /* round and round */
    look_at(slot, s);
    if (s == &other)
        write(slot, s, 0);
}
