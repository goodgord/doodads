/* SPDX-License-Identifier: GPL-3.0-only */
/* The songs in the FM-1's flash (core/shelf.h's store). 77 sectors of 4 KB, 0x93000 to 0xDFFFF. A song takes one to four of
 * them, anywhere. The shelf fills 72 at most, counting the song last removed, and a song is four at most: so there is always
 * room to write a song whole before its last copy goes. If the power goes in between, the last copy is still there.
 *
 * Each sector has eight bytes at 0xF00: whose it is, which part of how many, whether it still counts, a check, and a number that
 * goes up with each write. They are written last. The platform's update loader looks for "AT" at 0xF06 in some of these sectors
 * (fm1-base's plat.h): that is the top of the number here, which never gets so high. */
#include "plat.h"
#include "shelf.h"
#include "store.h"
#include <string.h>
#define LO PLAT_XDATA0_LO
#define NS ((PLAT_DATA_HI - LO) / SECTOR)
#define HEAD 0xF00u
#define USE (SECTOR - 8u)
_Static_assert(NS >= NSECTOR + 4, "room to write a song before its last copy goes");
_Static_assert(4 * USE >= SONG_PACKED && USE >= SECTOR - 32, "a song in as many sectors as the shelf counts");
typedef struct { uint8_t slot, part, live, sum; uint32_t seq; } head_t;    /* part: which, and how many << 4. live: 255, 0 once it is not */
enum { FREE = -1, BAD = -2 };
static int8_t owner[NS];
static uint8_t part_at[NS];
static uint32_t newest, size[NSONG + 1], seq_of[NSONG + 1], put_n;
static int put_to, io_slot = -1, last_used;
static uint8_t io[SONG_PACKED];

/* ---- the sound's interrupt held off while the song changes ---- */
static int depth;
static uint32_t was;
void hold(void)
{
    if (!depth++)
        was = plat_lock();
}
void let_go(void)
{
    if (!--depth)
        plat_unlock(was);
}

static uint32_t off(int i) { return LO + (uint32_t)i * SECTOR; }
static uint8_t check(const head_t *h)
{
    return (uint8_t)(0xA5u ^ h->slot ^ h->part * 7u ^ h->seq ^ h->seq >> 8 ^ h->seq >> 16 ^ h->seq >> 24);
}
static int head(int i, head_t *h)                          /* 1: it holds part of a song that counts */
{
    memcpy(h, plat_data(off(i) + HEAD), sizeof *h);
    return h->live == 255 && h->slot < NSONG && h->sum == check(h) && (h->part >> 4) >= 1 && (h->part >> 4) <= 4 && (h->part & 15) < h->part >> 4;
}
static void kill(int i)
{
    static uint8_t none;
    plat_data_write(off(i) + HEAD + 2u, &none, 1);
}
static uint32_t spread(uint32_t at) { return at < HEAD ? at : at + 8u; }     /* the eight bytes are stepped over */
static int gather(int slot, uint32_t seq, int boot)        /* a song's sectors into io: its bytes, 0 not all there */
{
    uint32_t n = 0;
    int parts = 0, got = 0;
    io_slot = -1;
    for (int i = 0; i < (int)NS; i++) {
        head_t h;
        int p, k;
        if (boot ? !head(i, &h) || h.slot != slot || h.seq != seq : owner[i] != slot)
            continue;
        p = boot ? h.part & 15 : part_at[i] & 15, k = boot ? h.part >> 4 : part_at[i] >> 4;
        const uint8_t *b = plat_data(off(i));
        const uint32_t to = (uint32_t)p * USE, room = SONG_PACKED - to < USE ? SONG_PACKED - to : USE;
        memcpy(io + to, b, room < HEAD ? room : HEAD);
        if (room > HEAD)
            memcpy(io + to + HEAD, b + HEAD + 8, room - HEAD);
        parts = k, got |= 1 << p;
    }
    if (!parts || got != (1 << parts) - 1)
        return 0;
    n = song_size(io[0] | io[1] << 8 | io[2] << 16 | (uint32_t)io[3] << 24, io[4] | io[5] << 8 | io[6] << 16 | (uint32_t)io[7] << 24);
    if (n > (uint32_t)parts * USE || !song_whole(io, n))
        return 0;
    io_slot = slot;
    return (int)n;
}
int store_boot(void)
{
    int at = -1;
    head_t h;
    memset(owner, FREE, sizeof owner), memset(size, 0, sizeof size), newest = 0, io_slot = -1;
    for (int i = 0; i < (int)NS; i++)
        if (head(i, &h) && h.seq > newest)
            newest = h.seq;
    last_used = (int)(newest % NS), depth = 0;
    for (int slot = 0; slot < NSONG; slot++)
        for (;;) {                                         /* the last copy that is whole. The others go */
            uint32_t seq = 0;
            int n, any = 0;
            for (int i = 0; i < (int)NS; i++)
                if (head(i, &h) && h.slot == slot && h.seq >= seq)
                    seq = h.seq, any = 1;
            if (!any)
                break;
            n = gather(slot, seq, 1);
            for (int i = 0; i < (int)NS; i++)
                if (head(i, &h) && h.slot == slot) {
                    if (n && h.seq == seq)
                        owner[i] = (int8_t)slot, part_at[i] = h.part;
                    else if (n || h.seq == seq)
                        kill(i);
                }
            if (n) {
                size[slot] = (uint32_t)n, seq_of[slot] = seq;
                if (at < 0 || seq > seq_of[at])
                    at = slot;
                break;
            }
            for (int i = 0; i < (int)NS; i++)              /* (a store that cannot be written: do not go round for ever) */
                if (head(i, &h) && h.slot == slot && h.seq == seq)
                    any = 2;
            if (any == 2)
                break;
        }
    return at;
}
int store_size(int slot) { return (int)size[slot]; }
const uint8_t *store_look(int slot, uint32_t *n)
{
    *n = size[slot];
    if (!*n || (io_slot != slot && !gather(slot, 0, 0)))
        return *n = 0, (const uint8_t *)0;
    return io;
}
static int blank(int i)
{
    const uint32_t *p = (const uint32_t *)(const void *)plat_data(off(i));
    for (uint32_t k = 0; k < SECTOR / 4; k++)
        if (p[k] != 0xFFFFFFFFu)
            return 0;
    return 1;
}
static int put(uint32_t to, const void *b, uint32_t n)     /* written, and read back */
{
    return !plat_data_write(to, b, n) && !memcmp(plat_data(to), b, n);
}
static int fresh(void)                                     /* a free sector, erased: each in turn, so that they wear alike. -1 none */
{
    for (int k = 0; k < (int)NS; k++) {
        last_used = (last_used + 1) % (int)NS;
        if (owner[last_used] != FREE)
            continue;
        if (blank(last_used) || (!plat_data_erase(off(last_used)) && blank(last_used)))
            return last_used;
    }
    return -1;
}
static int commit(int slot, uint32_t n)                    /* n bytes of io to flash as this slot's song. The sound plays on */
{
    int at[4], k = 0, ok = 1;
    const int parts = (int)((n + USE - 1) / USE), d = depth;
    if (d)
        depth = 0, plat_unlock(was);
    for (; k < parts && ok; k++) {
        const uint32_t from = (uint32_t)k * USE, m = n - from < USE ? n - from : USE;
        for (int go = 0; go < 4; go++) {
            at[k] = fresh();
            ok = at[k] >= 0;
            if (!ok)
                break;
            ok = put(off(at[k]), io + from, m < HEAD ? m : HEAD) && (m <= HEAD || put(off(at[k]) + spread(HEAD), io + from + HEAD, m - HEAD));
            owner[at[k]] = BAD;                            /* (its own, for now; for good if it did not take) */
            if (ok)
                break;
        }
    }
    if (ok) {
        newest++;
        for (int i = 0; i < parts && ok; i++) {
            static head_t h;                               /* (RAM, as the flash driver wants) */
            h.slot = (uint8_t)slot, h.part = (uint8_t)(i | parts << 4), h.live = 255, h.seq = newest, h.sum = check(&h);
            ok = put(off(at[i]) + HEAD, &h, sizeof h);
        }
    }
    if (ok) {
        for (int i = 0; i < (int)NS; i++)
            if (owner[i] == slot)
                kill(i), owner[i] = FREE;
        for (int i = 0; i < parts; i++)
            owner[at[i]] = (int8_t)slot, part_at[at[i]] = (uint8_t)(i | parts << 4);
        size[slot] = n, seq_of[slot] = newest, io_slot = slot;
    } else {
        for (int i = 0; i < k; i++)
            if (at[i] >= 0)
                kill(at[i]), owner[at[i]] = FREE;
        io_slot = -1;
    }
    if (d)
        was = plat_lock(), depth = d;
    return ok;
}
void store_begin(int slot, uint32_t n) { (void)n, hold(), put_to = slot, put_n = 0, io_slot = -1; }   /* (held: a note being recorded must not change the song halfway) */
void store_put(const uint8_t *b, int n)
{
    if (put_n + (uint32_t)n <= sizeof io)
        memcpy(io + put_n, b, (size_t)n), put_n += (uint32_t)n;
}
int store_end(void)
{
    let_go();
    return commit(put_to, put_n);
}
void store_remove(int slot)
{
    for (int i = 0; i < (int)NS; i++)
        if (owner[i] == slot) {
            if (slot < NSONG)
                kill(i);
            owner[i] = FREE;
        }
    size[slot] = 0;
    if (io_slot == slot)
        io_slot = -1;
}
int store_move(int from, int to)
{
    uint32_t n;
    if (to == NSONG) {                                     /* removed: its sectors are kept until the room is wanted, or a restart */
        store_remove(NSONG);
        for (int i = 0; i < (int)NS; i++)
            if (owner[i] == from)
                kill(i), owner[i] = NSONG;
        size[NSONG] = size[from], size[from] = 0, io_slot = -1;
        return 1;
    }
    if (!store_look(from, &n) || !commit(to, n))
        return 0;
    store_remove(from);
    return 1;
}
