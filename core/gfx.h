/* SPDX-License-Identifier: GPL-3.0-only */
/* Drawing: rectangles, text, and smooth-edged shapes, and the doodads' faceplates.
 * There is no picture of the whole screen in memory. Every frame the page is drawn once with nothing painted, to add up what
 * goes in each tile of the screen. Only the tiles that changed are then painted, a strip at a time, and handed to the machine.
 * So a page is drawn several times a frame: drawing must not change anything. What moves by itself moves while gfx_first is 1. */
#ifndef GFX_H
#define GFX_H
#include "app.h"
#define C(r, g, b) (uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3)
#define WHITE C(255, 255, 255)
#define GREY C(0xB3, 0xB3, 0xB3)
#define DIM C(0x55, 0x55, 0x55)
#define BACK C(0x0B, 0x0B, 0x0B)
#define RED C(0xFF, 0x55, 0x4D)
#define STRIP 40                                           /* rows painted at a time */
void app_show(int x, int y, int w, int h, const uint16_t *px);   /* from the machine: this part of the screen is now px, whose rows are SCR apart */
int gfx_frame(void (*page)(void), uint16_t *strip, int most);    /* strip: SCR * STRIP. most: pixels to paint at most, about, the rest next time; 0 all. The number painted */
void gfx_forget(void);                                     /* paint everything next time */
extern int gfx_first;
extern uint16_t *gfx_px;                                   /* the rows being painted, from gfx_y0 */
extern int gfx_y0, gfx_quiet, gfx_paint;
#define PX(x, y) gfx_px[((y) - gfx_y0) * SCR + (x)]
/* for anything that sets pixels itself: h stands for all that decides them. 0: nothing to paint */
int gfx_see(int x0, int y0, int x1, int y1, uint32_t h);
#define SEE(x0, y0, x1, y1, h) (gfx_quiet ? gfx_paint : gfx_see(x0, y0, x1, y1, h))
uint32_t gfx_sum(const void *p, int n);                    /* n bytes, in fours */
/* f drawn smaller: SMALL wide and high at x0, y0, darkened by dim. room: SCR * SMALL_ROOM */
#define SMALL 152
#define SMALL_ROOM 20
void gfx_small(void (*f)(const void *), const void *q, int x0, int y0, float dim, uint16_t *room);
extern int qx0, qy0, qx1, qy1;                             /* drawing stays inside this */
typedef struct { int x0, y0, x1, y1; } clip_t;
void clip(int x0, int y0, int x1, int y1);
clip_t clip_now(void);                                     /* as last set. (qx0.. may be less: the part being painted) */
void clip_in(int x0, int y0, int x1, int y1);              /* what is in both */
void clip_to(clip_t c);
void rect(int x, int y, int w, int h, uint16_t c);
void box(int x, int y, int w, int h, uint16_t c);
void text(int x, int y, const char *s, uint16_t c, int big);
void centre(int x, int y, const char *s, uint16_t c);
void centre_big(int x, int y, const char *s, uint16_t c);
void upward(int x, int y, const char *s, uint16_t c);      /* reads bottom to top, centred on y, its left edge at x */
void number(char *o, int v);
void join(char *o, const char *a, const char *b);          /* o may be a */
int len(const char *s);
uint16_t mix(uint16_t a, uint16_t b, float t);             /* 0: a, 1: b */
/* the shapes: in units placed by pen(). glaze(a) makes the ones after it see-through (1 solid) */
void glaze(float a);
void pen(float x, float y, float scale);
void disc(float x, float y, float r, uint16_t c);
void oval(float x, float y, float rx, float ry, uint16_t c);
void ring(float x, float y, float r, float w, uint16_t c);
void line(float x0, float y0, float x1, float y1, float w, uint16_t c);
void slab(float x, float y, float w, float h, float r, uint16_t c);   /* a rectangle about x, y with round corners */
void quad(const float p[8], uint16_t c);                   /* four corners, clockwise */
void arc(float x, float y, float rx, float ry, float a0, float a1, float w, uint16_t c);   /* turns, 0 right, 0.25 down */
/* a doodad's faceplate, the whole screen */
typedef struct {
    int type, page, row, rows, has[4], hot[4], last;       /* row of rows: which page of knobs; hot: being turned; last: the last note or drum */
    char label[4][20], value[4][20], count[12], title[32]; /* title: the page's */
    const char *preset, *msg;                              /* msg: shown in the preset's place, 0 none */
    float f[4], main[4], hit;                              /* the knobs, and the first page's, 0..1 */
    uint32_t t;
    int idle;                                              /* nothing on it moves by itself */
} face_t;
void face(const face_t *q);
/* a song's tape: its whole face from y0, cut off at y1 */
typedef struct { char title[24], about[40]; int colour, blank, hot, deck, on, ndood; uint16_t dood[8]; float turn, full; } cassette_t;
void cassette(const cassette_t *c, int y0, int y1);
void shelf_back(void);
uint16_t tape_colour(int k);
/* the mixer: a strip for each doodad */
typedef struct { float level, pan, hit; int mute, solo, heard, hot; uint16_t rgb; } strip_t;
void mixer_back(int x0, int w, int n);
void mixer_tape(int x, int w, const char *title, uint16_t rgb);
void mixer_strip(int x, int w, const strip_t *q);
#endif
