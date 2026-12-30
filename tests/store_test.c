/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1/store.c on a made-up flash, whose power goes at any moment. */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"
#include "shelf.h"
#include "store.h"
#define BASE PLAT_XDATA0_LO
#define SIZE (PLAT_DATA_HI - BASE)
static _Alignas(4) uint8_t fl[SIZE];
static int left = -1, locked, broken = -1, fails, checks;  /* left: bytes until the power goes */
static long wear[SIZE / 4096];
static jmp_buf dark;
#define CHECK(c, ...) (checks++, (c) ? 0 : (fails++, printf("FAILED %d: ", __LINE__), printf(__VA_ARGS__), printf("\n")))
uint32_t plat_lock(void) { return (uint32_t)locked++; }
void plat_unlock(uint32_t f) { locked = (int)f; }
const uint8_t *plat_data(uint32_t o) { return o >= BASE && o < PLAT_DATA_HI ? fl + (o - BASE) : 0; }
static void spend(void) { if (left >= 0 && !left--) longjmp(dark, 1); }
int plat_data_erase(uint32_t o)
{
    CHECK(!locked, "erased while the sound was held");
    wear[(o - BASE) / 4096]++;
    for (int i = 0; i < 4096; i += 64) spend(), memset(fl + (o - BASE) + i, 255, 64);
    return 0;
}
int plat_data_write(uint32_t o, const void *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        if (i % 16 == 0) spend();
        if ((int)((o - BASE) / 4096) != broken) fl[o - BASE + i] &= ((const uint8_t *)b)[i];
    }
    return 0;
}
static song_t s, t;
static uint8_t now[NSONG + 1][SONG_PACKED], *to;
static uint32_t nn[NSONG + 1];
static void into(const uint8_t *b, int n) { memcpy(to, b, (size_t)n), to += n; }
static void any(int big)
{
    song_new(&s);
    s.tempo = (uint16_t)(400 + rand() % 2000), s.made = (uint16_t)rand();
    while (s.nscene < 4) song_add_scene(&s);

    for (int n = big ? NNOTE : rand() % 900; n; n--) song_add(&s, rand() % 4, 1 + rand() % 3, rand() % 1500, 1 + rand() % 900, 30 + rand() % 60, 1 + rand() % 127);
}
static int is(int slot, const uint8_t *b, uint32_t n)
{
    uint32_t m;
    const uint8_t *p = store_look(slot, &m);
    return m == n && (!n || (p && !memcmp(p, b, n)));
}
static int used(void) { int n = 0; for (int i = 0; i <= NSONG; i++) if (store_size(i)) n += (int)SECTORS(store_size(i)); return n; }
int main(int argc, char **argv)
{
    static uint8_t next[SONG_PACKED];
    int cuts = 0, writes = 0, kept_old = 0, kept_new = 0;
    srand(argc > 1 ? (unsigned)atoi(argv[1]) : 1), memset(fl, 255, sizeof fl);
    CHECK(store_boot() == -1, "a blank flash holds nothing");
    for (int go = 0; go < 1500; go++) {
        const int slot = rand() % NSONG, what = rand() % 10;
        uint32_t n = 0;
        volatile int cut = 0;
        if (what < 7) {
            any(go % 40 == 0), to = next, n = song_pack(&s, into);
            if (used() + (int)SECTORS(n) - (store_size(slot) ? (int)SECTORS(store_size(slot)) : 0) > NSECTOR) {
                store_remove(NSONG), nn[NSONG] = 0;
                if (used() + (int)SECTORS(n) > NSECTOR) { int k = rand() % NSONG; store_remove(k), nn[k] = 0; continue; }
            }
        }
        left = rand() % 3 ? -1 : rand() % 1100;
        if (left >= 0 && what < 7 && rand() % 4) {         /* mostly in the last steps of a write: after the song itself, erased first or not */
            const int parts = (int)((n + 4087) / 4088);
            left = (int)(n / 16) + 64 * (rand() % (parts + 1)) + rand() % (3 * parts + 8);
        }
        if (setjmp(dark)) cut = 1;
        else if (what < 7) {
            hold(), store_begin(slot, n), song_pack(&s, store_put);
            CHECK(store_end(), "a write that did not work");
            let_go(), writes++;
        } else if (what == 7) store_remove(slot);
        else if (what == 8 && nn[slot]) store_move(slot, NSONG);
        else if (what == 9 && nn[NSONG] && !nn[slot]) CHECK(store_move(NSONG, slot), "one that does not come back");
        left = -1;
        if (cut) {                                         /* the last copy or the new one, whole; every other song as it was */
            cuts++, locked = 0;
            store_boot();
            if (what < 7) {
                const int a = is(slot, now[slot], nn[slot]), b = is(slot, next, n);
                CHECK(a || b, "power cut while writing: neither the old song nor the new one is there");
                kept_old += a, kept_new += b;
                if (b) memcpy(now[slot], next, n), nn[slot] = n;
            } else if (what < 9) {
                CHECK(is(slot, now[slot], nn[slot]) || !store_size(slot), "power cut while removing");
                nn[slot] = (uint32_t)store_size(slot);
            } else if (nn[NSONG] && !nn[slot]) {
                CHECK(is(slot, now[NSONG], nn[NSONG]) || !store_size(slot), "power cut while bringing back");
                if ((nn[slot] = (uint32_t)store_size(slot))) memcpy(now[slot], now[NSONG], nn[slot]);
            }
            nn[NSONG] = 0;
        } else if (what < 7) memcpy(now[slot], next, n), nn[slot] = n;
        else if (what == 7) nn[slot] = 0;
        else if (what == 8 && nn[slot]) memcpy(now[NSONG], now[slot], nn[slot]), nn[NSONG] = nn[slot], nn[slot] = 0;
        else if (what == 9 && nn[NSONG] && !nn[slot]) memcpy(now[slot], now[NSONG], nn[NSONG]), nn[slot] = nn[NSONG], nn[NSONG] = 0;
        CHECK(!locked, "the sound is left held");
        if (go % 10 == 0 || cut) for (int i = 0; i <= NSONG; i++) CHECK(is(i, now[i], nn[i]), "step %d: song %d is not as it was", go, i);
        if (go % 50 == 0) { store_boot(), nn[NSONG] = 0; for (int i = 0; i <= NSONG; i++) CHECK(is(i, now[i], nn[i]), "step %d: after a restart song %d is not as it was", go, i); }
        for (uint32_t i = 0; i < SIZE; i += 4096) CHECK(fl[i + 0xF06] != 'A' || fl[i + 0xF07] != 'T' || i >= 0x4000, "looks like an update");
    }
    /* a sector that does not take what is written */
    broken = 11;
    for (int i = 0; i < 100; i++) { any(0), to = next; uint32_t n = song_pack(&s, into); store_begin(3, n), song_pack(&s, store_put); CHECK(store_end() && is(3, next, n), "one bad sector stops the saving"); }
    CHECK(song_load(&t, next, song_pack(&s, 0)), "the last one is a song");
    long lo = wear[0], hi = 0;
    for (uint32_t i = 0; i < SIZE / 4096; i++) lo = wear[i] < lo ? wear[i] : lo, hi = wear[i] > hi ? wear[i] : hi;
    printf("%d writes, %d power cuts (%d kept the old song, %d the new); each sector erased %ld to %ld times\n%d checks, %d failed\n", writes, cuts, kept_old, kept_new, lo, hi, checks, fails);
    return !!fails;
}
