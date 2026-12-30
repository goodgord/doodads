/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef STRING_H
#define STRING_H
#include <stddef.h>
void *memcpy(void *restrict, const void *restrict, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
int strcmp(const char *a, const char *b);
size_t strlen(const char *);
#endif
