/* SPDX-License-Identifier: GPL-3.0-only */
/* The songs kept on the instrument, each a tape on a shelf. app_song is the one in the deck: it is written back to its own
 * place by shelf_keep. The machine it runs on supplies the store: NSONG places of one song each. */
#ifndef SHELF_H
#define SHELF_H
#include "song.h"
#define NSONG 32
/* from the machine: 1 if a song was there. There is one place more, NSONG, for the last song removed: it need not outlast a restart */
int store_read(int slot, song_t *to);
void store_write(int slot, const song_t *s);
void store_remove(int slot);

typedef struct { uint8_t used, word[2], colour, ends, nscene, ndood, type[MAXD]; uint16_t made, secs, tempo; } tape_t;
extern int shelf_cur;                                      /* the place of the song in the deck */
void shelf_boot(uint32_t seed);                            /* reads what is there, and puts a new song in the deck */
int shelf_count(void);                                     /* tapes, the one in the deck among them */
int shelf_slot(int i);                                     /* the i-th tape's place, oldest first */
int shelf_index(int slot);
const tape_t *shelf_tape(int slot);
void shelf_title(int slot, char out[24]);
void shelf_keep(void);                                     /* writes the song in the deck to its place */
/* these want shelf_keep first if the song in the deck has changed. 0: it could not be done */
int shelf_open(int slot);
int shelf_new(void);
int shelf_copy(int slot);                                  /* the copy's place + 1. The deck stays as it is */
int shelf_add(const void *bytes, uint32_t n, int slot);    /* a song from outside, at slot, or the first free place (-1): place + 1 */
int shelf_remove(int slot);                                /* if it was in the deck, another one is now */
int shelf_unremove(void);                                  /* the last one removed comes back: place + 1 */
void shelf_turn(int slot, int k, int n);                   /* k 0, 1 its two words, 2 its colour, 3 whether it goes round or stops */
#endif
