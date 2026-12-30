/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef STORE_H
#define STORE_H
int store_boot(void);                                      /* reads what is there: the place of the song written last, -1 none */
void hold(void);                                           /* the sound's interrupt waits until let_go */
void let_go(void);
#endif
