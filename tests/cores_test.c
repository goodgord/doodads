/* SPDX-License-Identifier: GPL-3.0-only */
/* The sound made by two cores, here two threads, against the same song made by one; the second core failing now and then;
 * and what is left out when a render takes too long. cores_test SEED */
#include "app.h"
#include "gfx.h"
#include "player.h"
#include "shelf.h"
#include "sound.h"
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
int store_size(int i) { return (void)i, 0; }
const uint8_t *store_look(int i, uint32_t *n) { return (void)i, *n = 0, (const uint8_t *)0; }
void store_begin(int i, uint32_t n) { (void)i, (void)n; }
void store_put(const uint8_t *b, int n) { (void)b, (void)n; }
int store_end(void) { return 1; }
int store_move(int a, int b) { return (void)a, (void)b, 1; }
void store_remove(int i) { (void)i; }
void app_show(int x, int y, int w, int h, const uint16_t *px) { (void)x, (void)y, (void)w, (void)h, (void)px; }

static void (*_Atomic job)(uint32_t);
static uint32_t job_n;
static atomic_int stop;
static int fail_every, runs, failed;
static void *core2(void *u)
{
    while (!stop) {
        void (*f)(uint32_t) = job;
        if (f) f(job_n), job = 0;
        else sched_yield();
    }
    return u;
}
static int refused;
static int run2(void (*f)(uint32_t), uint32_t n)
{
    failed = fail_every && ++runs % fail_every == 0;
    if (fail_every && runs % 97 == 0) return refused++, failed = 0, 0;
    if (!failed) job_n = n, job = f;                       /* (a failed one never begins) */
    return 1;
}
static int wait2(void)
{
    while (job) sched_yield();
    return failed ? -1 : 0;
}
static void sync2(void) { atomic_thread_fence(memory_order_seq_cst); }
static uint32_t ticks(void) { return 0; }
static const cores_t C = {run2, wait2, sync2, ticks};
#define N (44100 * 24 / 256 * 256)
static float a[2][N], b[2][N];
static void play(float o[2][N], int two)
{
    app_boot(), song_demo(&app_song);
    for (int t = 4; t < MAXD; t++) {                       /* eight doodads, all playing */
        const int from = t & 1 ? 2 : 3;
        dood_init(&app_song.dood[t], t + 1), song_add_dood(&app_song);
        for (int s = 0; s < app_song.nscene; s++) song_copy_clip(&app_song, s, from, s, t);
    }
    app_song_changed(), sound_cores(two ? &C : 0), player_song(1);
    for (int i = 0; i < N; i += 256) app_render(o[0] + i, o[1] + i, 256);
}
static int bad;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok" : "FAILED", what), bad += !ok; }
static double apart(void)                                  /* how far the two are apart, against how loud they are, dB */
{
    double d = 0, s = 0;
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < N; i++) d += (a[c][i] - b[c][i]) * (double)(a[c][i] - b[c][i]), s += a[c][i] * (double)a[c][i];
    return 10 * log10((d + 1e-20) / (s + 1e-20));
}
int main(void)
{
    pthread_t t;
    pthread_create(&t, 0, core2, 0);
    play(a, 0), play(b, 1);
    double x = apart();
    printf("one core and two: %.0f dB apart\n", x), check(x < -60, "two cores play what one does");
    fail_every = 7, play(b, 1), x = apart();
    printf("with failures (%d jobs refused): %.0f dB apart\n", refused, x), check(x < -60 && refused, "and what one does when the second fails");
    check(!sound_faults, "no block thrown away");
    fail_every = 0, play(b, 1);
    for (int i = 0; i < 40; i++) sound_busy(70, 256);
    check(sound_voices == 16, "70 percent busy: every voice");
    sound_busy(130, 256);
    check(sound_voices == 16, "one late block: every voice");
    for (int i = 0; i < 3; i++) sound_busy(120, 256);
    check(sound_voices == 8, "a run of late blocks: eight voices");
    for (int i = 0; i < 173 * 6; i++) sound_busy(60, 256);
    check(sound_voices == 16, "they come back");
    stop = 1, pthread_join(t, 0);
    return bad != 0;
}
