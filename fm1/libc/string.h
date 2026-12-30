/* SPDX-License-Identifier: GPL-3.0-only */
/* The few of these the FM-1 build has (felucca-bsp's chip/libc.c, and bridge.c). */
#pragma once
#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
int strcmp(const char *a, const char *b);
size_t strlen(const char *s);
