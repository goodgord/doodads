/* SPDX-License-Identifier: GPL-3.0-only */
/* The song, the player and the sound together, driven through the same controls as the instrument. */
#include "app.h"
#include "gfx.h"
#include "player.h"
#include "shelf.h"
#include "sound.h"
#include "write.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, count;
#define CHECK(c, ...) do { count++; if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static song_t store[NSONG + 1];                                /* the shelf's places */
static uint8_t there[NSONG + 1];
static uint8_t packed[NSONG + 1][SONG_PACKED];
static uint32_t packed_n[NSONG + 1], put_n;
static int put_to, wrong_n;
static int store_bad;                                      /* 1: nothing can be written */
int store_size(int i) { return (int)packed_n[i]; }
const uint8_t *store_look(int i, uint32_t *n) { return (*n = packed_n[i]) ? packed[i] : 0; }
static uint8_t put_b[SONG_PACKED];
static uint32_t put_want;
void store_begin(int i, uint32_t n) { put_to = i, put_n = 0, put_want = n; }
void store_put(const uint8_t *b, int n) { memcpy(&put_b[put_n], b, (size_t)n), put_n += (uint32_t)n; }
int store_end(void)
{
    if (store_bad) return 0;
    memcpy(packed[put_to], put_b, put_n), packed_n[put_to] = put_n;
    wrong_n += put_n != put_want, there[put_to] = 1, wrong_n += !song_load(&store[put_to], packed[put_to], put_n);
    return 1;
}
void store_remove(int i) { there[i] = 0, packed_n[i] = 0; }
int store_move(int a, int b)
{
    if (store_bad) return 0;
    memcpy(packed[b], packed[a], packed_n[a]), packed_n[b] = packed_n[a], store[b] = store[a], there[b] = there[a], store_remove(a);
    return 1;
}
static uint16_t app_fb[SCR * SCR];                         /* the screen */
void app_show(int x, int y, int w, int h, const uint16_t *px)
{
    for (int j = 0; j < h; j++) memcpy(&app_fb[(y + j) * SCR + x], px + j * SCR, (size_t)w * 2);
}
static void boot(void) { memset(there, 0, sizeof there), memset(packed_n, 0, sizeof packed_n), app_boot(); }
static float L[44100 * 60], R[44100 * 60];
static double run(double secs)                             /* render; the loudest sample */
{
    static double frame;
    uint32_t n = (uint32_t)(secs * 44100), at = 0;
    double pk = 0;
    for (; at < n; at += 128) {
        uint32_t k = n - at < 128 ? n - at : 128;
        app_render(L + at, R + at, k);
        for (uint32_t i = 0; i < k; i++) {
            double a = fabs(L[at + i]), b = fabs(R[at + i]);
            pk = a > pk ? a : pk, pk = b > pk ? b : pk;
        }
        if ((frame += k) >= 735)
            frame -= 735, app_frame(17);
    }
    return pk;
}
static void tap(int b) { app_button(b, 1); app_button(b, 0); }
static void idle(int ms) { while (ms > 0) app_frame(17), ms -= 17; }
static void go(int t)                                      /* to a doodad, by flicks */
{
    while (app_view.trk != t) idle(300), app_enc(EN_ALGO, (app_view.page == PG_CLIP ? 4 : 1) * (app_view.trk < t ? 1 : -1));
    idle(300);
}
static void step(int role, int n) { for (int i = 0; i < abs(n); i++) idle(300), app_enc(role, n > 0 ? 1 : -1); }
static double ticks(int t) { return t * 600.0 / (app_song.tempo * 96.0); }
static void shot(const char *f)
{
    FILE *o = fopen(f, "wb");
    for (int i = 0; i < 40; i++) app_frame(17);
    fprintf(o, "P6 240 240 255\n");
    for (int i = 0; i < SCR * SCR; i++) {
        int c = app_fb[i];
        fputc((c >> 11) * 255 / 31, o), fputc((c >> 5 & 63) * 255 / 63, o), fputc((c & 31) * 255 / 31, o);
    }
    fclose(o);
}
static void wav(const char *f, uint32_t n)
{
    FILE *o = fopen(f, "wb");
    uint32_t h[11] = {0x46464952, 36 + n * 4, 0x45564157, 0x20746D66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, n * 4};
    fwrite(h, 4, 11, o);
    for (uint32_t i = 0; i < n; i++) {
        int16_t s[2] = {(int16_t)(fmaxf(-1, fminf(1, L[i])) * 32767), (int16_t)(fmaxf(-1, fminf(1, R[i])) * 32767)};
        fwrite(s, 2, 2, o);
    }
    fclose(o);
}
static int count_clip(int sc, int t) { int n; song_clip(&app_song, sc, t, &n); return n; }

static void t_song(void)
{
    static song_t s, was;
    int n, a;
    song_new(&s);
    CHECK(song_valid(&s), "a new song is valid");
    song_add(&s, 0, 2, 96, 24, 60, 90), song_add(&s, 0, 1, 0, 24, 40, 90), song_add(&s, 0, 2, 0, 24, 64, 90);
    a = song_clip(&s, 0, 2, &n);
    CHECK(n == 2 && s.note[a].at == 0 && s.note[a + 1].at == 96, "a clip's notes are in order");
    song_add(&s, 0, 2, 96, 48, 60, 70);
    CHECK(s.nnote == 3, "the same start and pitch replaces");
    int c = song_copy_scene(&s, 0);
    CHECK(c == 1 && s.nnote == 6 && song_valid(&s), "a scene copies with its notes");
    song_clear(&s, 1, 2), song_add(&s, 1, 1, 10, 9, 41, 80);
    song_clip(&s, 0, 2, &n);
    CHECK(n == 2, "changing the copy leaves the original's notes alone");
    song_clip(&s, 0, 1, &n);
    CHECK(n == 1, "and its other clips");
    CHECK(song_remove_scene(&s, 0) && s.nscene == 1 && s.nnote == 2 && song_valid(&s), "removing a scene");
    CHECK(!song_remove_scene(&s, 0), "the last scene stays");
    srand(1);                                              /* random edits: always valid, never past the end */
    for (int i = 0; i < 60000; i++) {
        int sc = rand() % s.nscene, t = rand() % s.ndood, k = rand() % 200;
        if (k == 0) song_copy_scene(&s, sc);
        else if (k == 1 && s.nscene > 20) song_remove_scene(&s, sc);
        else if (k == 2) song_clear(&s, sc, t);
        else if (k == 3 && s.ndood < MAXD) dood_init(&s.dood[s.ndood], rand() % NTYPE), song_add_dood(&s);
        else if (k == 4 && s.ndood > 5) song_remove_dood(&s, rand() % s.ndood);
        else if (k < 20 && s.nnote) { int j = rand() % s.nnote; song_change(&s, j, rand() % 6144, rand() % (is_kit(&s, s.note[j].trk) ? 11 : 128)); }
        else song_add(&s, sc, t, rand() % 6144, 1 + rand() % 500, rand() % (is_kit(&s, t) ? 11 : 128), 1 + rand() % 127);
        if (i % 50 == 0 && !song_valid(&s)) { CHECK(0, "valid after edit %d", i); break; }
    }
    CHECK(song_valid(&s) && s.nnote > 500, "60,000 random edits (%d notes, %d scenes)", s.nnote, s.nscene);
    for (int i = 0; s.nnote < NNOTE; i++) song_add(&s, 0, 1, i % 6144, 5, i / 6144 + 30, 90);
    was = s;
    CHECK(!song_add(&s, 0, 3, 6143, 5, 1, 90) && !memcmp(&was, &s, sizeof s), "a full song refuses a note and is unchanged");
}
static void t_record(void)
{
    boot();
    CHECK(run(0.5) < 1e-3, "silent at rest");
    step(EN_ALGO, 1);
    CHECK(app_view.trk == 1, "ALGORITHM moves to the next doodad");
    app_enc(EN_K1, 0), app_button(B_REC, 1), app_button(B_REC, 0);
    CHECK(pl.on && pl.rec && pl.countin == BAR, "REC counts a bar in");
    CHECK(run(ticks(BAR - 6)) > 0.05, "the count-in clicks");
    CHECK(app_song.nnote == 0 && pl.countin > 0, "nothing yet");
    app_key(4, 1);                                          /* a little early for the first beat */
    run(ticks(6 + 40)), app_key(4, 0);
    run(ticks(96 - 40 + 5)), app_key(7, 1), run(ticks(48)), app_key(7, 0);   /* a little late for beat 2 */
    CHECK(count_clip(0, 1) == 2, "two notes (%d)", count_clip(0, 1));
    CHECK(app_song.note[0].at == 0 && app_song.note[1].at == 96, "on the grid: %d %d", app_song.note[0].at, app_song.note[1].at);
    CHECK(abs(app_song.note[1].len - 48) <= 2, "as long as they were held: %d", app_song.note[1].len);
    CHECK(app_song.note[0].pitch == 57, "the key's pitch");
    int p0 = pl.pos;
    run(ticks(4 * BAR));
    CHECK(pl.on && pl.scene == 0 && abs(pl.pos - p0) <= 1, "it loops after four bars");
    tap(B_REC);
    CHECK(pl.on && !pl.rec, "REC again: recording off, still looping");
    tap(B_PLAY);
    CHECK(!pl.on, "PLAY stops");
    run(3);
    CHECK(run(0.5) < 2e-3, "and it falls silent");
    tap(B_ARP);
    CHECK(app_song.nnote == 0, "undo takes the recording back");
    tap(B_ARP);
    CHECK(app_song.nnote == 2, "undo again returns it");
    /* played early by less than half a step while looping: heard once, not again when the player reaches it */
    boot(), go(2), tap(B_REC), run(ticks(BAR + 90));
    app_key(10, 1), run(ticks(3)), app_key(10, 0);
    CHECK(app_song.note[0].at == 96, "early note goes on beat 2 (%d)", app_song.note[0].at);
    sound_silence(), run(ticks(2));
    CHECK(player_sounding() == 0, "the player does not repeat the note just played early");
    run(ticks(3)); CHECK(player_sounding() == 0, "nor just after");
    run(ticks(4 * BAR + 3)); CHECK(player_sounding() == 1, "the next time round it plays it");
    run(ticks(4));
    /* the last moment of the loop goes to its start */
    run(ticks(4 * BAR - pl.pos % (4 * BAR) - 4)), app_key(12, 1), run(ticks(1)), app_key(12, 0);
    CHECK(app_song.nnote == 2 && app_song.note[0].at == 0, "the end of the loop rounds to its start");
    for (int i = 0; i < app_song.nnote; i++) CHECK(app_song.note[i].at < 4 * BAR && app_song.note[i].at % 24 == 0, "on the grid");
    tap(B_PLAY);
    /* drums: the white keys; a black key plays nothing */
    boot(), tap(B_REC), run(ticks(BAR + 2)), app_key(0, 1), app_key(1, 1), app_key(2, 1);
    CHECK(count_clip(0, 0) == 2, "two drums");
    app_key(0, 0), app_key(1, 0), app_key(2, 0), tap(B_PLAY);
}
static void t_scenes(void)
{
    boot(), idle(1000);
    song_add(&app_song, 0, 1, 0, 24, 50, 90);
    step(EN_SELECT, 1), step(EN_SELECT, 9), app_enc(EN_SELECT, 30);
    CHECK(app_song.nscene == 1, "however far down you turn, no scene is made");
    app_enc(EN_SELECT, -1), step(EN_SELECT, 1), tap(B_SEL);
    CHECK(app_song.nscene == 2 && app_view.scene == 1 && app_song.nnote == 2, "SEL on the new scene's place copies");
    CHECK(app_view.page == PG_CLIP, "and stays with the clips");
    step(EN_SELECT, 1), tap(B_SEQ);
    CHECK(app_song.nscene == 3 && app_song.nnote == 2, "SEQ there makes an empty one");
    step(EN_SELECT, 1), step(EN_K1, -2), tap(B_SEL);
    CHECK(app_song.nscene == 4 && app_song.nnote == 3, "KNOB 1 there picks another scene to copy");
    step(EN_SELECT, 1), tap(B_PLAY);
    CHECK(app_song.nscene == 4 && pl.on && pl.scene == 3, "PLAY there leaves the place and loops the last scene");
    tap(B_PLAY), tap(B_HOME);
    CHECK(app_view.page == PG_MAP, "a tap on HOME leaves the map open");
    step(EN_SELECT, -3), tap(B_SEL);
    CHECK(app_song.nscene == 5 && app_view.scene == 4, "SEL on the map copies to the end");
    CHECK(!count_clip(4, app_view.trk), "(an empty clip)");
    tap(B_SEQ), tap(B_SEQ);
    CHECK(app_song.nscene == 4, "SEQ twice on an empty clip on the map removes the scene");
    tap(B_HOME);
    app_button(B_HOME, 1), idle(500), app_button(B_HOME, 0);
    CHECK(app_view.page == PG_CLIP, "HOME held closes when let go");
}
static const note_t *only(int sc, int t) { int n, a = song_clip(&app_song, sc, t, &n); return &app_song.note[a]; }
static void t_notes(void)
{
    boot(), idle(500);
    song_add(&app_song, 0, 1, 96, 24, 50, 90), song_add(&app_song, 0, 1, 0, 24, 48, 90), song_add(&app_song, 0, 2, 48, 24, 70, 90);
    tap(B_EDIT), step(EN_ALGO, 1), step(EN_K1, 1), step(EN_ALGO, 1), step(EN_K1, 1);
    CHECK(only(0, 1)->pitch == 48 && app_song.dood[1].knob[0] != 255 && app_view.trk == 2 && app_song.dood[2].knob[0] != 255 &&
          app_song.scene[0].bars[1] == 4 && app_song.scene[0].bars[2] == 4, "after EDIT the knobs are the sound's, on every doodad");
    step(EN_SELECT, 1), step(EN_ALGO, -1), tap(B_EDIT);
    step(EN_ALGO, 1), step(EN_K1, 2);
    CHECK(app_view.trk == 1 && only(0, 1)->pitch == 50, "a slow turn highlights the first note, KNOB 1 moves it up");
    step(EN_K1, 1), step(EN_K2, 4);
    CHECK(song_find(&app_song, 0, 1, 96, 51) >= 0 && count_clip(0, 1) == 2, "KNOB 2 moves it later");
    step(EN_K1, -1);
    CHECK(song_find(&app_song, 0, 1, 96, 49) >= 0 && count_clip(0, 1) == 2, "it steps over a note in the way, and loses neither");
    step(EN_K3, 2), step(EN_K4, 3);
    const note_t *m = &app_song.note[song_find(&app_song, 0, 1, 96, 49)];
    CHECK(m->len == 48 && m->vel == 102, "KNOB 3 its length, KNOB 4 its loudness: %d %d", m->len, m->vel);
    step(EN_K2, -40);
    CHECK(song_find(&app_song, 0, 1, 0, 49) >= 0, "it stops at the clip's start");
    tap(B_ARP);
    CHECK(song_find(&app_song, 0, 1, 0, 48) >= 0 && song_find(&app_song, 0, 1, 96, 50) >= 0, "one undo takes the whole run back");
    step(EN_ALGO, 2);
    CHECK(app_view.trk == 1, "through both notes");
    step(EN_ALGO, 1);
    CHECK(app_view.trk == 2, "then on to the next doodad");
    step(EN_ALGO, -1), step(EN_K1, 1);
    CHECK(app_view.trk == 1 && song_find(&app_song, 0, 1, 96, 51) >= 0, "back again lands on the last note");
    tap(B_SEQ);
    CHECK(count_clip(0, 1) == 1, "SEQ removes the highlighted note");
    go(0), idle(300);
    for (int i = 0; i < 12; i++) app_enc(EN_ALGO, 1), app_frame(34);
    CHECK(app_view.trk == 1 && app_song.ndood == 4 && app_view.page == PG_CLIP, "a long flick goes on by one doodad (%d)", app_view.trk);
    boot(), idle(500), song_add(&app_song, 0, 0, 0, 24, 10, 90), step(EN_ALGO, 1), step(EN_K1, 5), step(EN_K3, 3);
    CHECK(only(0, 0)->pitch == 10 && only(0, 0)->len == 24, "a drum stays in the kit, and has no length");
    srand(4), boot(), song_demo(&app_song), app_song_changed(), tap(B_PLAY);
    for (int i = 0; i < 6000; i++) {                       /* anything at all, with the song going */
        int w = rand() % 40;
        if (w < 28) app_enc(rand() % NE, rand() % 9 - 4);
        else if (w < 34) app_key(rand() % NKEY, rand() & 1);
        else app_button(rand() % NB, rand() & 1);
        app_frame((uint32_t)(rand() % 60));
        static float x[2][64];
        app_render(x[0], x[1], 64);
        if (!song_valid(&app_song)) { CHECK(0, "valid after control %d", i); break; }
    }
    CHECK(song_valid(&app_song) && !sound_faults, "6,000 random controls: %d doodads, %d scenes, %d notes", app_song.ndood, app_song.nscene, app_song.nnote);
    for (int b = 0; b < NB; b++) app_button(b, 0);
    for (int k = 0; k < NKEY; k++) app_key(k, 0);
}
static void t_copy(void)
{
    boot(), idle(500), song_add_scene(&app_song), song_add_scene(&app_song);
    for (int i = 0; i < 3; i++) song_add(&app_song, 0, 3, i * 100, 24 + i, 60 + i, 90 + i), song_add(&app_song, 0, 0, i * 24, 24, i, 90);
    song_add(&app_song, 2, 3, 7, 24, 40, 90), app_song.scene[0].bars[3] = 2;
    song_t was = app_song;
    go(3), tap(B_HOME), tap(B_SAVE), step(EN_SELECT, 2), tap(B_SAVE);
    int n, a = song_clip(&app_song, 0, 3, &n), m, b = song_clip(&app_song, 2, 3, &m), same = n == 3 && m == 3;
    for (int i = 0; i < 3 && same; i++) { note_t q = app_song.note[b + i]; q.scene = 0; same = !memcmp(&q, &app_song.note[a + i], sizeof q); }
    CHECK(same && app_song.scene[2].bars[3] == 2 && app_song.nnote == 9, "SAVE, two scenes down, SAVE: an exact copy, in place of the old notes");
    CHECK(app_view.page == PG_MAP && app_song.nscene == 3, "still on the map");
    tap(B_ARP);
    CHECK(!memcmp(was.note, app_song.note, app_song.nnote * sizeof(note_t)) && app_song.nnote == was.nnote && app_song.scene[2].bars[3] == 4, "undo");
    step(EN_SELECT, -2), tap(B_SAVE), step(EN_ALGO, -3), tap(B_SAVE);
    CHECK(app_song.nnote == was.nnote, "a tune does not go on the drums");
    step(EN_ALGO, 2), tap(B_SAVE);
    CHECK(count_clip(0, 2) == 3, "but does on another doodad");
    step(EN_SELECT, 1), tap(B_SAVE), step(EN_SELECT, -1), tap(B_SAVE);
    CHECK(count_clip(0, 2) == 3, "an empty clip is not picked up");
    tap(B_SEQ), step(EN_SELECT, 1), tap(B_SEQ);
    CHECK(app_song.nscene == 3, "SEQ cancels the copy; the next one asks");
    tap(B_SEQ);
    CHECK(app_song.nscene == 2, "and the one after removes the scene");
    tap(B_HOME), step(EN_SELECT, -1), go(3), tap(B_SAVE), step(EN_SELECT, 4), tap(B_SAVE);
    CHECK(app_view.page == PG_CLIP && app_song.nscene == 2 && count_clip(1, 3) == 3, "it works zoomed in, and makes no scene");
}
static void t_move(void)
{
    static song_t was;
    boot(), idle(500), song_demo(&app_song), app_song_changed(), was = app_song;
    const int N = app_song.nscene;
    int had[8];
    for (int i = 0; i < N; i++) { had[i] = 0; for (int t = 0; t < 4; t++) had[i] += count_clip(i, t); }
    tap(B_HOME), step(EN_SELECT, 1), step(EN_K4, 2);
    int c = 0;
    for (int t = 0; t < 4; t++) c += count_clip(3, t);
    CHECK(app_view.scene == 3 && c == had[1] && app_song.scene[3].title == was.scene[1].title && app_song.scene[1].title == was.scene[2].title, "KNOB 4 moves a scene down two");
    CHECK(song_valid(&app_song) && app_song.nnote == was.nnote, "and the song is whole");
    tap(B_ARP);
    CHECK(!memcmp(&was, &app_song, sizeof was), "one undo puts it back");
    app_enc(EN_K4, 99);
    CHECK(app_view.scene == N - 1 && song_valid(&app_song), "it stops at the end");
    app_enc(EN_K4, -99);
    CHECK(app_view.scene == 0 && song_valid(&app_song), "and at the start");
    tap(B_ARP); CHECK(!memcmp(&was, &app_song, sizeof was), "undone again");
    tap(B_HOME), step(EN_SELECT, -9), step(EN_SELECT, 1), tap(B_PLAY), run(0.5), tap(B_HOME);
    int at = pl.pos;
    step(EN_K4, 1);
    CHECK(pl.on && pl.scene == 2 && pl.next == -1 && pl.pos >= at && app_view.scene == 2, "the scene playing goes on playing as it moves");
    tap(B_PLAY);
}
static void t_faces(void)
{
    for (int ty = 0; ty < NTYPE; ty++) {
        static uint16_t was[SCR * SCR];
        boot(), idle(500), dood_init(&app_song.dood[0], ty), sound_load(0), tap(B_SEL), idle(100);
        memcpy(was, app_fb, sizeof was);
        for (int p = 0; p < NPAGE; p++) {
            for (int k = 0; k < 4; k++) app_enc(EN_K1 + k, 200), app_frame(17), app_enc(EN_K1 + k, -400), app_frame(17);
            app_key(7, 1), app_frame(17), app_key(7, 0), step(EN_SELECT, 1);
        }
        CHECK(memcmp(was, app_fb, sizeof was), "faceplate %d shows its knobs", ty);
    }
}
static void t_screen(void)                                 /* only what changed is painted: the same picture as painting it all */
{
    static const int B[] = {B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_REC, B_FX, B_GLO, B_HOME, B_SEL};
    static uint16_t was[SCR * SCR];
    int wrong = 0, seen = 0;
    srand(11);
    boot(), song_demo(&app_song), app_song_changed();
    for (int go = 0; go < 150; go++) {
        app_most = go & 1 ? 6000 : 0;
        for (int i = 0; i < 6; i++) {
            const int k = rand() % 3;
            if (!k) tap(B[rand() % 14]); else if (k == 1) app_enc(rand() % NE, rand() % 5 - 2); else { int n = rand() % NKEY; app_key(n, 1), app_frame(17), app_key(n, 0); }
            app_frame(17);
        }
        if (go % 15 == 14 && app_view.page == PG_CLIP) tap(B_LFO), tap(B_EDIT);   /* the chords */
        if (pl.on) tap(B_PLAY);
        idle(2600);                                        /* messages gone, the camera there */
        memcpy(was, app_fb, sizeof was);
        gfx_forget(), app_most = 0, app_frame(0);
        const int ty = app_view.trk < app_song.ndood ? app_song.dood[app_view.trk].type : 0;
        if ((app_view.page == PG_PANEL || app_view.page == PG_PICK) && (ty == D_SWIRLER || ty == D_CLANGER || app_view.page == PG_PICK)) continue;   /* (these have parts that move) */
        seen |= 1 << app_view.page;
        wrong += memcmp(was, app_fb, sizeof was) != 0;
    }
    CHECK(!wrong, "%d pictures of 150 differ from the whole page painted", wrong);
    CHECK((seen & 0x1E9) == 0x1E9, "pages looked at: %x", seen);
    app_most = 0;
}
static void t_doodads(void)
{
    boot(), idle(500), song_add(&app_song, 0, 3, 0, 24, 60, 90), song_add(&app_song, 0, 2, 0, 24, 61, 90);
    go(3), step(EN_ALGO, 2);
    CHECK(app_view.page == PG_PICK && app_song.ndood == 4, "right past the last doodad opens the chooser and adds nothing");
    tap(B_REC); CHECK(app_view.page == PG_CLIP, "REC closes it"); tap(B_PLAY), step(EN_ALGO, 1);
    step(EN_ALGO, 5), app_key(5, 1);
    double pk = run(0.4);
    app_key(5, 0);
    CHECK(pk > 0.01, "the choice can be played: %.3f", pk);
    app_enc(EN_PRESET, 2), tap(B_HOME);
    CHECK(app_view.page == PG_CLIP && app_song.ndood == 4 && app_view.trk == 3, "HOME cancels");
    go(3), step(EN_ALGO, 2), step(EN_ALGO, 8);
    int ty = app_song.dood[4].type;
    app_enc(EN_PRESET, 1), tap(B_SEL);
    CHECK(app_song.ndood == 5 && app_view.trk == 4 && app_song.dood[4].type == ty && app_song.dood[4].preset == 1, "SEL adds it with the sound chosen");
    CHECK(app_view.page == PG_CLIP, "and shows its clip");
    go(2), tap(B_SEL);
    CHECK(app_view.page == PG_PANEL, "a tap on SEL opens the doodad");
    for (int i = 0; i < 5; i++) { step(EN_SELECT, 1); app_enc(EN_K1, 3); }
    CHECK(app_song.dood[2].knob[20] != 255 && app_view.scene == 0, "SELECT goes through its pages of knobs");
    app_enc(EN_PRESET, 1);
    CHECK(app_song.dood[2].preset == 1 && app_song.dood[2].knob[20] == 255, "a new sound brings its own knobs");
    tap(B_SEL), app_button(B_SEL, 1), app_key(3, 1), app_key(3, 0), app_button(B_SEL, 0);
    CHECK(app_view.page == PG_CLIP, "SEL held for a loud note does not open it");
    tap(B_ENV); CHECK(app_view.page == PG_PANEL, "ENV opens it at the envelope");
    tap(B_SEQ); CHECK(app_song.ndood == 5, "SEQ once removes nothing");
    tap(B_SEQ); CHECK(app_song.ndood == 4 && count_clip(0, 2) == 1 && only(0, 2)->pitch == 60, "twice removes it; the rest move up with their clips");
    tap(B_ARP); CHECK(app_song.ndood == 5 && count_clip(0, 2) == 1 && only(0, 2)->pitch == 61, "undo brings it back");
    for (int i = 0; app_song.ndood < MAXD && i < 9; i++) go(app_song.ndood - 1), step(EN_ALGO, 1 + count_clip(0, app_view.trk)), tap(B_SEL);
    int kits = 0;
    for (int t = 0; t < app_song.ndood; t++) kits += is_kit(&app_song, t);
    CHECK(app_song.ndood == MAXD && kits == 2, "eight at most, two of them kits (%d, %d)", app_song.ndood, kits);
}
/* the first version's songs */
static void t_old(void)
{
    static struct { uint32_t magic; uint16_t tempo; uint8_t nscene, quant; uint8_t dood[4][6], scene[32][6]; uint16_t nnote, spare; note_t note[2048]; } o;
    o.magic = SONG_MAGIC, o.tempo = 1230, o.nscene = 2, o.nnote = 2;
    for (int t = 0; t < 4; t++) o.dood[t][0] = (uint8_t)t, o.dood[t][1] = 90, memset(&o.dood[t][2], 255, 4);
    o.dood[1][2] = 77;
    for (int i = 0; i < 32; i++) memcpy(o.scene[i], (uint8_t[]){1, 4, 2, 4, 1, 0}, 6);
    o.note[0] = (note_t){24, 24, 3, 90, 0, 0}, o.note[1] = (note_t){48, 24, 60, 90, 1, 3};
    CHECK(sizeof o == 16612 && app_add(&o, sizeof o), "a song from the first version loads");
    CHECK(app_song.tempo == 1230 && app_song.nscene == 2 && app_song.scene[1].bars[2] == 2 && app_song.dood[1].knob[0] == 77 &&
          app_song.dood[2].preset == 2 && app_song.note[1].pitch == 60, "with everything in its place");
    CHECK(!app_add(&o, 500) && app_song.tempo == 1230, "anything else is refused, and the song stays");
}
static int same(const song_t *a, const song_t *b)          /* (what lies past the last note, scene and doodad does not count) */
{
    int ok = !memcmp(a, b, offsetof(song_t, dood)) && a->nnote == b->nnote && a->made == b->made && !memcmp(a->note, b->note, a->nnote * sizeof(note_t)) &&
             !memcmp(a->dood, b->dood, a->ndood * sizeof(dood_t));
    for (int i = 0; ok && i < a->nscene; i++) {
        const scene_t *p = &a->scene[i], *q = &b->scene[i];
        ok = p->repeats == q->repeats && p->title == q->title && p->prog == q->prog && !memcmp(p->bars, q->bars, a->ndood) &&
             !memcmp(p->part, q->part, a->ndood * sizeof(part_t));
    }
    return ok;
}
static uint8_t bytes[SONG_PACKED + 64];
static uint32_t nbytes;
static void to_bytes(const uint8_t *b, int n) { memcpy(bytes + nbytes, b, (size_t)n), nbytes += (uint32_t)n; }
static void any_song(song_t *s, int notes)                 /* everything anywhere in its range */
{
    song_new(s);
    s->tempo = (uint16_t)(400 + rand() % 2001), s->made = (uint16_t)rand(), s->quant = (uint8_t)(rand() % NQ), s->key = (uint8_t)(rand() % 25);
    s->ends = rand() & 1, s->word[0] = rand() & 31, s->word[1] = rand() & 31, s->colour = (uint8_t)(rand() % 10);
    s->ndood = (uint8_t)(notes < NNOTE ? 1 + rand() % MAXD : MAXD), s->nscene = (uint8_t)(notes < NNOTE ? 1 + rand() % NSCENE : NSCENE);
    for (int t = 0; t < s->ndood; t++) {
        dood_init(&s->dood[t], rand() % NTYPE), s->dood[t].level = rand() & 127, s->dood[t].mix = (uint8_t)rand(), s->dood[t].preset = rand() & 15;
        for (int i = 4; i < (int)sizeof(dood_t); i++) if (notes == NNOTE || rand() % 5 == 0) ((uint8_t *)&s->dood[t])[i] = (uint8_t)(rand() % (notes == NNOTE ? 255 : 256));
    }
    for (int i = 0; i < s->nscene; i++) {
        s->scene[i].repeats = (uint8_t)(1 + rand() % 16), s->scene[i].title = (uint8_t)(rand() % NTITLE), s->scene[i].prog = (uint8_t)(rand() % 13);
        for (int t = 0; t < s->ndood; t++) {
            s->scene[i].bars[t] = (uint8_t)(1 + rand() % 16);
            if (notes == NNOTE || rand() & 1) s->scene[i].part[t] = (part_t){(uint8_t)(1 + rand() % 200), (uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand(), (uint16_t)rand()};
        }
    }
    for (int i = 0; i < notes; i++) {
        const int t = rand() % s->ndood;
        song_add(s, rand() % s->nscene, t, rand() % (MAXBARS * BAR), 1 + rand() % (MAXBARS * BAR), rand() % (is_kit(s, t) ? 11 : 128), 1 + rand() % 127);
    }
}
static void t_pack(void)
{
    static song_t a, b;
    int wrong = 0, big = 0, let = 0;
    srand(3);
    for (int go = 0; go < 300; go++) {
        any_song(&a, go < 20 ? NNOTE : rand() % 1500);
        nbytes = 0, song_pack(&a, to_bytes);
        wrong += nbytes != song_pack(&a, 0) || nbytes > SONG_PACKED || !song_valid(&a) || !song_load(&b, bytes, nbytes) || !same(&a, &b);
        big = (int)nbytes > big ? (int)nbytes : big;
        if (go % 10 == 0)                                  /* one bit wrong, or cut short: refused, whatever it is */
            for (int k = 0; k < 40; k++) {
                const uint32_t at = (uint32_t)rand() % nbytes;
                bytes[at] ^= 1 << k % 8, let += song_load(&b, bytes, nbytes), bytes[at] ^= 1 << k % 8;
                let += song_load(&b, bytes, at);
            }
    }
    CHECK(!wrong, "%d songs of 300 do not come back as they were", wrong);
    CHECK(!let, "%d damaged songs were let in", let);
    printf("the largest of them packs to %d bytes, of %d at most\n", big, SONG_PACKED);
    for (int go = 0; go < 20000; go++) {                   /* damage with the check made right again: no harm done */
        static uint8_t c[400];
        uint32_t sum = 2166136261u, n = 60 + (uint32_t)rand() % 300;
        for (uint32_t i = 0; i < n; i++) c[i] = (uint8_t)(rand() % (rand() & 1 ? 256 : 6));
        memcpy(c, "DOD4", 4), memcpy(c + 4, &n, 4), memcpy(c + 8, (uint8_t[]){0x4C, 4, 1, 0, (uint8_t)(1 + rand() % 3), 0, (uint8_t)(1 + rand() % 2)}, 7);
        for (uint32_t i = 0; i < n - 4; i++) sum = (sum ^ c[i]) * 16777619u;
        memcpy(c + n - 4, &sum, 4);
        if (song_load(&b, c, n)) CHECK(song_valid(&b), "a song made of rubbish is let in only if it can be played");
    }
    song_new(&a), nbytes = 0, song_pack(&a, to_bytes), printf("a new song: %u bytes\n", nbytes);
    song_demo(&a), nbytes = 0, song_pack(&a, to_bytes), printf("the demo song, %d notes: %u bytes\n", a.nnote, nbytes);
}
static void t_room(void)                                   /* a store filled by large songs */
{
    static song_t a;
    int n = 0;
    boot(), srand(8), any_song(&a, NNOTE), nbytes = 0, song_pack(&a, to_bytes);
    while (app_add(bytes, nbytes)) n++;
    CHECK(n == (NSECTOR - 4) / 4 && shelf_room() == 4 && shelf_count() == n, "%d of the largest songs fit, %d sectors left", n, shelf_room());
    CHECK(!app_add_demo() && shelf_count() == n && song_valid(&app_song), "then the shelf is full");
    tap(B_GLO), step(EN_SELECT, 40), tap(B_SEL);
    CHECK(shelf_count() == n && app_view.page == PG_SONGS, "for a new song too");
    tap(B_GLO), app_enc(EN_K3, 1), idle(1500);
    a = app_song;
    CHECK(same(&store[shelf_cur], &a), "a change to a song is still saved");
    tap(B_GLO), step(EN_SELECT, -40), tap(B_SEQ), tap(B_SEQ), tap(B_ARP);
    CHECK(shelf_count() == n, "and one removed comes back");
    tap(B_SEQ), tap(B_SEQ);
    CHECK(shelf_count() == n - 1 && app_add_demo() && shelf_count() == n, "removing one makes room");
    /* no room at all: the change waits until there is */
    for (int i = 0; i < NSONG; i++) if (!there[i] && shelf_room() > 0) { any_song(&a, 1200); store_begin(i, song_pack(&a, 0)), song_pack(&a, store_put), store_end(); }
    const int was = shelf_cur;
    any_song(&a, NNOTE), a.made = app_song.made, app_song = a, app_song_changed(), app_enc(EN_K3, 1), idle(1500);
    CHECK(!same(&store[was], &app_song) && song_valid(&store[was]), "with no room the stored song stays as it was");
    tap(B_GLO), step(EN_SELECT, -40), tap(B_SEL);
    CHECK(shelf_cur == was, "and the open one is not left unsaved");
    a = app_song, tap(B_SEQ), tap(B_SEQ), idle(1500);
    CHECK(same(&store[was], &a), "until one is removed");
    CHECK(!wrong_n, "every song stored can be read back");
    boot(), app_add_demo(), idle(1500);
    const int at = shelf_cur;
    a = store[at], store_bad = 1, app_song.tempo += 10, app_enc(EN_K3, 1), idle(1500);
    CHECK(same(&store[at], &a), "a store that fails keeps the song as it was");
    store_bad = 0, a = app_song, idle(1500);
    CHECK(same(&store[at], &a), "and it is tried again");
}
/* ---- the part writer ---- */
static int in_key(const song_t *s, int sc, int tr)         /* every note in the key and inside the clip */
{
    int n, a = song_clip(s, sc, tr, &n), ok = 1;
    const int kit = is_kit(s, tr), end = s->scene[sc].bars[tr] * BAR;
    for (int i = a; i < a + n; i++)
        ok &= s->note[i].at + s->note[i].len <= end && (kit ? s->note[i].pitch < NDRUM_ : write_scale(s->key) >> (s->note[i].pitch % 12) & 1);
    return ok;
}
static int chord_note(const song_t *s, int pitch, int deg) /* 0 no, 1 root, 2 third, 3 fifth */
{
    uint16_t in = write_scale(s->key);
    int up = -1, at[7], home = (s->key - 1) / 2;
    for (int i = 0; i < 12; i++) if (in >> ((home + i) % 12) & 1) at[++up] = (home + i) % 12;
    for (int k = 0; k < 3; k++) if (pitch % 12 == at[(deg + 2 * k) % 7]) return k + 1;
    return 0;
}
static void t_tunes(void)
{
    static song_t s;
    int two = 0, start = 0, home = 0, range = 0, back = 0, many = 0, moves = 0, step = 0, still = 0, far = 0;
    const int all = write_styles(D_CROONER);
    CHECK(!strcmp(write_style(D_CROONER, all - 5), "tune") && !strcmp(write_style(D_CROONER, all - 1), "riff"), "the tunes are the last five styles");
    for (int st = all - 5; st < all; st++)
        for (int go = 0; go < 1500; go++) {
            uint8_t deg[MAXBARS];
            int n, a, bar = -1;
            uint32_t beat[2] = {0, 0};
            song_new(&s), dood_init(&s.dood[1], D_CROONER);
            s.key = (uint8_t)(go % NKEYS + 1), s.scene[0].prog = (uint8_t)(go / 5 % NPROG + 1), s.scene[0].bars[1] = go % 3 ? 4 : 8;
            s.scene[0].part[1] = (part_t){(uint8_t)(st + 1), (uint8_t)(go % 8 + 1), (uint8_t)(go % 9), (uint8_t)(go % 255 + 1), 0};
            write_part(&s, 0, 1), write_chords(&s, 0, deg), a = song_clip(&s, 0, 1, &n);
            for (int i = a; i < a + n; i++) {
                const note_t *q = &s.note[i];
                if (q->at % BAR == 0) start += !chord_note(&s, q->pitch, deg[q->at / BAR]);
                if (q->at / BAR == 0) beat[0] |= 1u << q->at / T16;
                if (q->at / BAR == 2) beat[1] |= 1u << (q->at - 2 * BAR) / T16;
                range += q->pitch < 57 || q->pitch > 91, bar = q->at / BAR;
                if (i > a) {
                    const int d = abs(q->pitch - s.note[i - 1].pitch);
                    two += q->at < s.note[i - 1].at + s.note[i - 1].len, moves++, step += d == 1 || d == 2, still += !d, far += d > 12;
                }
            }
            const int k = chord_note(&s, s.note[a + n - 1].pitch, deg[bar]);
            home += k != 1 && k != 2;
            if (go % 9 < 7) many++, back += beat[0] == beat[1];
        }
    CHECK(!two && !range, "a tune is one note at a time, where a voice could sing it (%d, %d)", two, range);
    CHECK(!start && !home, "bars start on the chord, and the last note is its root or third (%d, %d)", start, home);
    CHECK(back == many, "the first bar's rhythm comes back in the third: %d of %d", back, many);
    CHECK(step * 100 > moves * 45 && still * 100 < moves * 20 && far * 200 < moves, "mostly by step (%d%%), seldom the same note (%d%%) or a big leap (%d)", step * 100 / moves, still * 100 / moves, far);
    boot(), dood_init(&app_song.dood[2], D_CROONER), app_song_changed(), go(2), tap(B_LFO), tap(B_SEL);
    CHECK(app_song.scene[0].part[2].style == all - 4, "Crooner starts with a tune");
    app_song.scene[0].part[2].style = 0;
    CHECK(write_style_of(&app_song, 0, 2) == 0, "but one written before there were tunes is still pads");
    go(3), app_enc(EN_K1, -1);
    CHECK(app_song.scene[0].part[3].style == all, "the style knob goes round: left from pads is a riff");
}
static void t_write(void)
{
    static song_t s, was;
    int parts = 0, wrong = 0, empty = 0, over = 0, busier = 0, pairs = 0;
    for (int ty = 0; ty < NTYPE; ty++)
        for (int st = 0; st < write_styles(ty); st++)
            for (int go = 0; go < 60; go++) {
                part_t *p = &s.scene[0].part[1];
                int n, few = 0, low = 128, high = 0;
                song_new(&s), dood_init(&s.dood[1], ty);
                s.key = (uint8_t)(go % NKEYS + 1), s.scene[0].prog = (uint8_t)(go % NPROG + 1), s.scene[0].bars[1] = (uint8_t)(go % 5 ? 4 : go % 16 + 1);
                for (int busy = 1; busy <= 8; busy += 7) {
                    *p = (part_t){(uint8_t)(st + 1), (uint8_t)busy, (uint8_t)(go % 9), (uint8_t)(go * 4 + 1), 0};
                    const int ok = write_part(&s, 0, 1), a = song_clip(&s, 0, 1, &n);
                    parts++, wrong += !ok || !song_valid(&s) || !in_key(&s, 0, 1) || !write_own(&s, 0, 1), empty += !n;
                    if (busy == 1) few = n;
                    for (int i = a; i < a + n; i++) {
                        low = s.note[i].pitch < low ? s.note[i].pitch : low, high = s.note[i].pitch > high ? s.note[i].pitch : high;
                        over += ty == D_SQUELCHER && i > a && s.note[i].at == s.note[i - 1].at;
                    }
                }
                over += ty == D_SQUELCHER ? low < 45 || high > 86 : ty && (low < 28 || high > 96);
                pairs++, busier += n >= few;
            }
    CHECK(!wrong && !empty, "%d parts: %d not valid or out of key, %d empty", parts, wrong, empty);
    CHECK(!over, "Squelcher gets one note at a time, and every part is in a sensible range (%d)", over);
    CHECK(busier == pairs, "busier never means fewer notes: %d of %d", busier, pairs);
    song_new(&s);
    s.scene[0].part[1].seed = 9, write_part(&s, 0, 1), was = s, song_clear(&s, 0, 1), write_part(&s, 0, 1);
    CHECK(same(&s, &was), "the same settings write the same part");
    CHECK(s.key && s.scene[0].prog == 1, "the first tune chooses the key and chords");
    song_new(&s), write_part(&s, 0, 0);
    CHECK(!s.key, "a beat does not");
    {                                                      /* chords played by hand lead */
        uint8_t deg[MAXBARS];
        static const uint8_t ch[4][3] = {{62, 65, 69}, {58, 62, 65}, {60, 65, 69}, {60, 64, 67}};       /* Dm Bb F C */
        char t[8], all[40] = "";
        song_new(&s);
        for (int b = 0; b < 4; b++) for (int k = 0; k < 3; k++) song_add(&s, 0, 3, b * BAR, BAR - 9, ch[b][k], 90);
        write_part(&s, 0, 1), write_chords(&s, 0, deg);
        for (int b = 0; b < 4; b++) write_chord_text(&s, deg[b], t), strcat(all, t), strcat(all, " ");
        CHECK(!s.scene[0].prog && !strcmp(all, "Dm A# F C "), "a bassline follows chords that were played: %s", all);
        int n, a = song_clip(&s, 0, 1, &n);
        CHECK(s.note[a].pitch % 12 == 2 && in_key(&s, 0, 1), "from the first note");
    }
    song_new(&s);
    for (int i = 0; s.nnote < NNOTE - 3; i++) song_add(&s, 0, 3, i % 6144, 5, i / 6144 + 30, 90);
    song_add(&s, 0, 1, 5, 5, 60, 90), was = s;
    CHECK(!write_part(&s, 0, 1) && s.nnote == was.nnote && !memcmp(s.note, was.note, s.nnote * sizeof(note_t)), "no room: the notes stay");

    boot(), go(1), tap(B_LFO);
    CHECK(app_view.page == PG_WRITE && !count_clip(0, 1), "LFO opens the writer, and nothing is written yet");
    app_enc(EN_K1, 1);
    CHECK(!count_clip(0, 1), "nor by choosing a style");
    app_button(B_SEL, 1), app_key(5, 1), app_key(5, 0), app_button(B_SEL, 0);
    CHECK(!count_clip(0, 1), "nor by holding SEL for a loud note");
    tap(B_SEL);
    CHECK(count_clip(0, 1) && app_view.page == PG_WRITE, "SEL writes");
    was = app_song, idle(4000), tap(B_SEL);
    CHECK(!same(&was, &app_song) && write_own(&app_song, 0, 1), "SEL again writes another");
    tap(B_ARP);
    CHECK(same(&was, &app_song), "ARP goes back to the last one");
    idle(4000), app_enc(EN_K2, 1), app_enc(EN_K2, 1), app_enc(EN_K2, 1);
    CHECK(!same(&was, &app_song), "a knob changes the part");
    tap(B_ARP);
    CHECK(same(&was, &app_song), "and one ARP undoes the whole turn");
    go(3), tap(B_SEL), tap(B_EDIT);
    CHECK(app_view.page == PG_CHORDS, "EDIT goes to the key and chords");
    was = app_song, idle(4000), app_enc(EN_K1, 2);
    CHECK(app_song.key == (was.key + 3) % 24 + 1 && in_key(&app_song, 0, 1) && in_key(&app_song, 0, 3) && write_own(&app_song, 0, 1), "another key: both parts follow");
    idle(4000), app_enc(EN_K3, 3);
    CHECK(app_song.scene[0].prog == 4 && in_key(&app_song, 0, 1) && write_own(&app_song, 0, 3), "and other chords");
    tap(B_LFO), step(EN_ALGO, 1), app_enc(EN_K1, 1);        /* the pitch of a note by hand */
    was = app_song, tap(B_LFO), tap(B_EDIT), idle(4000), app_enc(EN_K1, 1);
    const int mine = count_clip(0, 3);
    CHECK(app_view.trk == 3 && !write_own(&app_song, 0, 3) && mine, "a part changed by hand is the player's");
    {
        int n, a = song_clip(&app_song, 0, 3, &n);
        CHECK(!memcmp(&app_song.note[a], &was.note[a], (size_t)n * sizeof(note_t)), "and stays as it is in another key");
    }
    tap(B_EDIT), app_enc(EN_K1, 3);
    CHECK(count_clip(0, 3) == mine, "and under the style knob");
    tap(B_LFO);
    CHECK(app_view.page == PG_CLIP, "LFO closes it");
    go(1), app_enc(EN_K1, 4);
    CHECK(app_song.scene[0].bars[1] == 8 && write_own(&app_song, 0, 1), "a longer clip is still a written one");
    tap(B_LFO), idle(400), app_enc(EN_SELECT, 1), tap(B_SEL);
    CHECK(app_song.nscene == 2 && count_clip(1, 1) && write_own(&app_song, 1, 1), "a new scene from the writer's page");
    /* each type's first style, heard */
    for (int ty = 0; ty < NTYPE; ty++) {
        boot(), dood_init(&app_song.dood[1], ty), app_song_changed(), go(1), tap(B_LFO), tap(B_SEL);
        if (ty == D_FISTFUL) {
            char t[20];
            sound_knob_text(1, 0, 0, t);
            CHECK(!strcmp(t, "in key"), "Fistful's keys play the key's chords: %s", t);
        }
        tap(B_PLAY);
        const double pk = run(2.5);
        CHECK(pk > 0.02 && pk <= 1.0 && !sound_faults, "%s plays its part: %.3f", DOODAD[ty].title, pk);
    }
}
static void t_save(void)                                 /* a song put back as the page does it plays the same */
{
    static song_t keep;
    static float a[44100 * 4];
    for (int i = 0; i < 2; i++) {
        boot();
        if (!i) song_demo(&keep);
        app_song = keep, app_song_changed(), step(EN_SELECT, 2), tap(B_PLAY), run(4);
        if (!i) memcpy(a, L, sizeof a);
    }
    CHECK(!memcmp(a, L, sizeof a), "the same song sounds the same");
    keep.scene[1].repeats = 0, app_song = keep, app_song_changed();
    CHECK(app_song.nscene == 1 && !app_song.nnote, "a damaged song is replaced by a new one");
}
static void t_shelf(void)
{
    static song_t a, b;
    char x[24], y[24];
    boot(), idle(3000);
    CHECK(!there[0] && shelf_count() == 1, "a song with nothing done to it is not written");
    app_enc(EN_PRESET, 1), idle(500);
    CHECK(!there[0], "a change waits a second");
    idle(1000), a = app_song;
    CHECK(there[0] && same(&store[0], &a) && a.made == 1, "then the song is written");
    tap(B_GLO), shelf_title(0, x);
    CHECK(app_view.page == PG_SONGS, "GLO shows the songs");
    step(EN_SELECT, 5), tap(B_SEL);
    CHECK(app_view.page == PG_CLIP && shelf_count() == 2 && shelf_cur == 1 && app_song.made == 2, "the blank tape starts a new song");
    tap(B_GLO), step(EN_SELECT, -1), tap(B_SEL);
    CHECK(app_view.page == PG_MAP && shelf_count() == 1 && same(&app_song, &a), "opening another drops one with nothing done to it");
    tap(B_GLO), step(EN_SELECT, 1), tap(B_SEL), app_enc(EN_PRESET, 2), b = app_song, tap(B_GLO), step(EN_SELECT, -1), tap(B_SEL);
    CHECK(there[1] && same(&store[1], &b) && same(&app_song, &a), "a change made just before opening another song is kept");
    tap(B_GLO), step(EN_SELECT, 1), tap(B_PLAY);
    CHECK(pl.on && !pl.loop && shelf_cur == 1 && app_view.page == PG_SONGS && same(&app_song, &b), "PLAY plays the highlighted tape");
    tap(B_PLAY);
    CHECK(!pl.on, "and stops it");
    step(EN_SELECT, -1), app_enc(EN_K1, 1), app_enc(EN_K3, 1), shelf_title(0, y);
    CHECK(strcmp(x, y) && store[0].word[0] == (a.word[0] + 1) % 32 && same(&app_song, &b), "KNOB 1 changes a tape's title, not the open song");
    app_enc(EN_K1, -1), app_enc(EN_K3, -1);
    CHECK(same(&store[0], &a), "and back");
    tap(B_SAVE), shelf_title(2, y);
    CHECK(shelf_count() == 3 && there[2] && store[2].word[0] == a.word[0] && strstr(y, " 2"), "SAVE copies a tape: %s", y);
    step(EN_SELECT, -9), tap(B_SEQ);
    CHECK(there[0], "SEQ once removes nothing");
    step(EN_SELECT, 1), step(EN_SELECT, -1), tap(B_SEQ);
    CHECK(there[0], "nor once more after moving");
    tap(B_SEQ);
    CHECK(!there[0] && shelf_count() == 2 && same(&app_song, &b), "twice removes it, and the open song stays");
    tap(B_ARP);
    CHECK(there[0] && same(&store[0], &a) && shelf_index(0) == 0, "ARP brings it back to where it was");
    step(EN_SELECT, 1), tap(B_SEQ), tap(B_SEQ);
    CHECK(!there[1] && shelf_cur != 1 && song_valid(&app_song) && app_view.page == PG_SONGS, "removing the open song opens the next");
    tap(B_ARP);
    CHECK(there[1] && same(&store[1], &b), "and it comes back too");
    for (int i = 0; i < 40; i++) app_add_demo();
    CHECK(shelf_count() == NSONG, "%d songs at most", NSONG);
    a = app_song, tap(B_GLO), step(EN_SELECT, 40), idle(2000), a = app_song, tap(B_SEL);
    CHECK(shelf_count() == NSONG && same(&a, &app_song), "a full shelf says so and changes nothing");
    step(EN_SELECT, -1), tap(B_SAVE);
    CHECK(shelf_count() == NSONG, "nor is there room for a copy");
    for (int i = 0; i < NSONG; i++) for (int j = 0; j < i; j++) {
        shelf_title(i, x), shelf_title(j, y);
        CHECK(strcmp(x, y), "two tapes are called %s", x);
    }
    a = app_song, app_start(5, 7);
    CHECK(shelf_cur == 7 && same(&app_song, &store[7]) && shelf_count() == NSONG, "all are there after switching on again");
    for (int i = 0; i < NSONG; i++) step(EN_SELECT, 0), tap(B_GLO), app_view.page == PG_SONGS ? (tap(B_SEQ), tap(B_SEQ)) : (void)0, tap(B_GLO);
    while (shelf_count() > 1) shelf_remove(shelf_slot(0));
    shelf_remove(shelf_cur);
    CHECK(shelf_count() == 1 && song_valid(&app_song), "removing them all leaves a new song");
}
static void t_length(void)
{
    static song_t a;
    boot(), go(1), app_song.scene[0].bars[1] = 2;
    song_add(&app_song, 0, 1, 24, 30, 45, 100), song_add(&app_song, 0, 1, BAR + 48, BAR, 50, 90), song_add(&app_song, 0, 0, 0, 24, 0, 100);
    a = app_song, step(EN_K1, 1);
    CHECK(app_song.scene[0].bars[1] == 3 && count_clip(0, 1) == 3, "KNOB 1 is the length, and the new bar repeats the first");
    step(EN_K1, 3);
    CHECK(app_song.scene[0].bars[1] == 6 && count_clip(0, 1) == 6 && song_find(&app_song, 0, 1, 5 * BAR + 48, 50) >= 0 &&
          song_find(&app_song, 0, 1, 4 * BAR + 24, 45) >= 0 && song_valid(&app_song), "two bars, three times over");
    shot("build/l0.ppm"), step(EN_K1, -4);
    CHECK(same(&a, &app_song), "turning back leaves the clip as it was");
    app_enc(EN_K1, 99), idle(5000), tap(B_ARP);
    CHECK(same(&a, &app_song), "one undo takes back the whole turn");
    tap(B_ARP);
    CHECK(app_song.scene[0].bars[1] == 16 && count_clip(0, 1) == 16, "and one more redoes it");
    tap(B_ARP), app_enc(EN_K1, -1), app_enc(EN_K3, 1), app_enc(EN_K1, 1);
    CHECK(count_clip(0, 1) == 2 && app_song.scene[0].bars[1] == 2, "notes hidden by a shorter length come back, not repeated");
    app_enc(EN_K1, 1), app_enc(EN_K3, 1), app_enc(EN_K1, -1), app_enc(EN_K3, 1);
    int k = app_song.dood[1].knob[0], v = app_song.dood[1].level;
    tap(B_EDIT), app_enc(EN_K1, 5);
    CHECK(app_song.dood[1].knob[0] != k && app_song.dood[1].level == v && app_song.scene[0].bars[1] == 2, "EDIT switches the knobs to the sound");
    tap(B_EDIT), app_enc(EN_K1, 1);
    CHECK(app_song.scene[0].bars[1] == 3, "and back");
    int n = app_song.nnote;
    tap(B_SEQ), tap(B_SEL), tap(B_SEQ), tap(B_SEL), idle(3000);
    CHECK(app_song.nnote == n && app_song.ndood == 4, "SEQ once in two places removes nothing");
    tap(B_SEQ), tap(B_SEQ);
    CHECK(app_song.nnote == 1, "twice clears the clip");
    tap(B_ARP);
    CHECK(app_song.nnote == n, "and undo brings it back");
    boot(), go(1), app_song.scene[0].bars[1] = 1;
    for (int i = 0; i < NNOTE; i++) song_add(&app_song, 0, 1, i % BAR, 9, 40 + i / BAR, 90);
    app_enc(EN_K1, 4);
    CHECK(app_song.nnote == NNOTE && app_song.scene[0].bars[1] == 5 && song_valid(&app_song), "a full song gets longer without the repeat");
}
static double side(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)x[i] * x[i]; return sqrt(s / n); }
static void t_mixer(void)
{
    boot(), tap(B_HOME), tap(B_EDIT);
    CHECK(app_view.page == PG_MIX, "EDIT on the song page opens the mixer");
    tap(B_EDIT);
    CHECK(app_view.page == PG_MAP, "and closes it");
    tap(B_EDIT), go(2), app_enc(EN_K1, -5), app_enc(EN_K2, 4), app_enc(EN_K3, 6), app_enc(EN_K4, 200);
    dood_t *d = &app_song.dood[2];
    CHECK(d->level == 85 && dood_pan(d) == 12 && d->knob[20] == sound_mix(2, 2) && sound_mix(2, 3) == 127, "the knobs set level, pan, echo and reverb");
    app_enc(EN_K2, -5);
    CHECK(dood_pan(d) == 0, "the pan stops in the middle on the way past");
    app_enc(EN_K2, -99);
    CHECK(dood_pan(d) == -64, "and at the left");
    tap(B_SEL);
    CHECK(d->mix & 128 && dood_pan(d) == -64 && !sound_audible(2) && sound_audible(1) && d->level == 85 && app_view.page == PG_MIX, "SEL mutes, and the level stays");
    app_enc(EN_PRESET, 1);
    CHECK(d->mix & 128 && dood_pan(d) == -64 && d->level == 85, "another sound keeps the mute, pan and level");
    tap(B_SEL), tap(B_SEQ), go(1);
    CHECK(sound_audible(2) && !sound_audible(1) && !(app_song.dood[1].mix & 128), "SEQ solos it");
    tap(B_SEQ);
    CHECK(sound_audible(2) && sound_audible(1) && !sound_audible(0), "and another with it");
    tap(B_SEL);
    CHECK(!sound_audible(1), "a mute counts for more than a solo");
    tap(B_HOME);
    CHECK(app_view.page == PG_MAP, "HOME goes to the song page");
    app_song_changed();
    CHECK(sound_audible(2) && !sound_audible(1), "opening a song keeps mutes, not solos");
}
static void t_heard(int ty, int end)                       /* what the mixer does to the sound */
{
    for (; ty < end; ty++) {
        double on, off, l, r;
        const int k = ty == D_THUMPER ? 0 : 7;
        boot(), dood_init(&app_song.dood[1], ty), app_song.scene[0].bars[1] = 1, app_song.scene[0].repeats = 16;
        for (int i = 0; i < 4; i++) song_add(&app_song, 0, 1, i * 96, 90, ty == D_THUMPER ? k : 55, 110);
        app_song_changed(), go(1), tap(B_HOME), tap(B_EDIT), app_enc(EN_K3, 99), app_enc(EN_K4, 99);
        player_loop(0, 0), on = run(2), tap(B_SEL), run(3), off = run(0.5);
        CHECK(on > 0.01 && off < on * 0.03, "%s muted is silent, its echo and reverb too: %.4f, %.4f", DOODAD[ty].title, on, off);
        tap(B_SEL), run(0.5);
        CHECK(run(1) > on * 0.2, "%s comes back", DOODAD[ty].title);
        app_enc(EN_K3, -99), app_enc(EN_K4, -99), app_enc(EN_K2, -99), run(3), run(1), l = side(L, 44100), r = side(R, 44100);
        CHECK(l > r * 2, "%s to the left: %.4f %.4f", DOODAD[ty].title, l, r);
        app_enc(EN_K2, 99), app_enc(EN_K2, 99), run(3), run(1), l = side(L, 44100), r = side(R, 44100);
        CHECK(r > l * 2, "%s to the right: %.4f %.4f", DOODAD[ty].title, l, r);
        go(0), tap(B_SEQ), run(3), off = run(0.5);
        CHECK(pl.on && off < on * 0.03, "%s is silent when another is soloed: %.4f", DOODAD[ty].title, off);
    }
}
static void t_clear(void)                                  /* SEQ on the song page */
{
    static song_t was;
    boot(), song_demo(&app_song), app_song_changed(), step(EN_SELECT, 1), tap(B_HOME), was = app_song;
    const int bass = count_clip(1, 1);
    tap(B_SEQ);
    CHECK(app_song.nscene == 5 && !count_clip(1, 0) && count_clip(1, 1) == bass && count_clip(2, 0), "SEQ clears only the highlighted clip");
    tap(B_ARP);
    CHECK(count_clip(1, 0) && app_song.nnote == was.nnote, "ARP brings it back");
    tap(B_SEQ), tap(B_SEQ);
    CHECK(app_song.nscene == 5, "a second press only asks about the scene");
    idle(3000), tap(B_SEQ);
    CHECK(app_song.nscene == 5, "and asks again after a while");
    tap(B_SEQ);
    CHECK(app_song.nscene == 4 && song_valid(&app_song), "twice on an empty clip removes the scene");
    tap(B_ARP);
    CHECK(app_song.nscene == 5 && app_song.nnote == was.nnote && !memcmp(app_song.note, was.note, was.nnote * sizeof(note_t)), "one ARP brings back the scene and the clip");
}
static void t_new(void)                                    /* a new scene from the song page */
{
    boot(), song_demo(&app_song), app_song_changed(), tap(B_HOME), step(EN_SELECT, 4), shot("build/g0.ppm");
    CHECK(app_song.nscene == 5 && app_view.scene == 4, "at the last scene");
    step(EN_SELECT, 1), shot("build/g1.ppm");
    CHECK(app_song.nscene == 5, "down from the last scene only asks");
    step(EN_SELECT, -1), tap(B_SAVE), tap(B_SEQ);
    CHECK(app_song.nscene == 5, "up cancels");
    step(EN_SELECT, 1), tap(B_SEQ);
    CHECK(app_song.nscene == 6 && app_view.scene == 5 && song_scene_empty(&app_song, 5) && app_view.page == PG_MAP, "SEQ makes an empty one");
    step(EN_SELECT, 1), app_enc(EN_K1, -3), tap(B_SEL);
    CHECK(app_song.nscene == 7 && count_clip(6, 0) == count_clip(2, 0) && count_clip(6, 0), "SEL copies the scene KNOB 1 picks");
    step(EN_SELECT, 1), tap(B_HOME);
    CHECK(app_song.nscene == 7 && app_view.page == PG_CLIP, "HOME leaves without making one");
    boot(), tap(B_HOME), step(EN_ALGO, 1), shot("build/g2.ppm");
    for (int i = 0; i < 40; i++) step(EN_SELECT, 1), tap(B_SEQ);
    CHECK(app_song.nscene == NSCENE && song_valid(&app_song), "up to the most a song holds");
    shot("build/g3.ppm");
    while (app_song.ndood > 1) song_remove_dood(&app_song, 1);
    app_song.nscene = 1, app_song_changed(), tap(B_HOME), step(EN_SELECT, 1), shot("build/g4.ppm");
}
static void t_round(void)                                  /* a song of one scene, one bar, twice */
{
    boot(), song_add(&app_song, 0, 0, 0, 24, 0, 100), app_song.scene[0].bars[0] = 1, app_song.scene[0].repeats = 2, app_song_changed(), tap(B_HOME), tap(B_PLAY);
    run(ticks(9 * BAR));
    CHECK(pl.on && !pl.loop, "a song of one scene goes round");
    tap(B_GLO), app_enc(EN_K4, 1), run(ticks(3 * BAR));
    CHECK(!pl.on, "and stops when it is set to");
}
static void t_play(void)
{
    boot();
    song_new(&app_song);
    app_song.nscene = 3;
    song_add(&app_song, 0, 0, 0, 24, 0, 100);              /* one bar of drums under a two-bar bass */
    app_song.scene[0].bars[1] = 2, song_add(&app_song, 0, 1, 0, 40, 45, 100);
    song_add(&app_song, 1, 3, 0, 1500, 60, 100), app_song.scene[1].bars[3] = 1, app_song.scene[1].repeats = 2;
    song_add(&app_song, 2, 2, 0, 24, 60, 100), app_song.scene[2].bars[2] = 3;
    CHECK(song_scene_bars(&app_song, 0, -1) == 2 && song_scene_bars(&app_song, 2, -1) == 3, "the longest clip with notes sets a scene's length");
    tap(B_HOME), tap(B_PLAY);                              /* zoomed out: the song */
    const int bar_scene[7] = {0, 0, 1, 1, 2, 2, 2};
    for (int b = 0; b < 7; b++) {
        run(ticks(BAR / 2));
        CHECK(pl.on && pl.scene == bar_scene[b] && app_view.scene == bar_scene[b], "bar %d plays and shows scene %d", b, bar_scene[b]);
        run(ticks(BAR / 2));
    }
    run(ticks(4));
    CHECK(pl.on && pl.scene == 0 && app_view.scene == 0, "after its last scene the song starts again");
    run(ticks(7 * BAR));
    CHECK(pl.on && pl.scene == 0, "and again");
    tap(B_EDIT), run(ticks(7 * BAR));
    CHECK(pl.on && pl.scene == 0 && app_view.page == PG_MIX, "with the mixer open too");
    tap(B_EDIT), tap(B_GLO), app_enc(EN_K4, 1);
    CHECK(app_song.ends && pl.on, "KNOB 4 on the shelf sets it to stop");
    tap(B_GLO), tap(B_HOME), run(ticks(7 * BAR));
    CHECK(!pl.on, "the song ends after its last scene");
    step(EN_SELECT, -2), run(0.1), tap(B_PLAY), run(ticks(50)), app_enc(EN_SELECT, 2);
    CHECK(pl.scene == 0 && pl.next == 2, "SELECT while playing picks what comes next");
    run(ticks(2 * BAR));
    CHECK(pl.scene == 2, "and it comes at the scene's end");
    tap(B_PLAY), tap(B_HOME), app_enc(EN_SELECT, -2), tap(B_PLAY);
    run(ticks(9 * BAR));
    CHECK(pl.on && pl.scene == 0 && app_view.scene == 0, "zoomed in, PLAY loops the scene in view");
    app_enc(EN_SELECT, 1), run(ticks(6 * BAR));
    CHECK(pl.on && pl.scene == 1, "SELECT moves the loop to another scene");
    tap(B_HOME), run(ticks(3 * BAR));
    CHECK(pl.scene == 2, "zooming out lets the song play on");
    tap(B_HOME), run(ticks(8 * BAR));
    CHECK(pl.on && pl.scene == 2, "zooming in loops again, even in the last scene");
    tap(B_REC), tap(B_HOME), run(ticks(8 * BAR));
    CHECK(pl.on && pl.rec && pl.scene == 2, "recording loops when zoomed out too");
    tap(B_REC), run(ticks(4 * BAR));
    CHECK(!pl.on, "recording off while zoomed out: the song goes on to its end");
}
static void t_sound(void)
{
    double worst = 0;
    boot();
    static int total;
    for (int ty = 0; ty < NTYPE; ty++) {
        int c = sound_presets(ty);
        const int t = 1, kit = ty == D_THUMPER;
        total += c;
        CHECK(c > 0, "presets");
        sound_drop(0), dood_init(&app_song.dood[0], D_STACKER), sound_load(0);
        dood_init(&app_song.dood[t], ty);
        go(t);
        for (int k = 0; k < c; k++) {
            app_song.dood[t].preset = (uint8_t)k;
            sound_load(t);
            double loud = 0;
            for (int d = 0; d < (kit ? 11 : 1); d++) {
                static const int W[11] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18};
                app_key(kit ? W[d] : 12, 1);
                double pk = run(kit ? 0.12 : 0.35);
                if (!kit && pk < 0.02) pk = run(3), printf("%s %s swells to %.3f\n", DOODAD[ty].title, sound_preset_title(ty, k), pk);
                app_key(kit ? W[d] : 12, 0);
                if (kit) CHECK(pk > 0.004, "kit %s, sound %s: %.4f", sound_preset_title(ty, k), sound_drum_title(d), pk);
                loud = pk > loud ? pk : loud;
            }
            CHECK(loud > 0.01 && loud < 1.2, "%s %s: peak %.3f", DOODAD[ty].title, sound_preset_title(ty, k), loud);
            worst = loud > worst ? loud : worst;
        }
        app_song.dood[t].preset = 0, sound_load(t);
        for (int p = 0; p < NPAGE; p++)
            for (int k = 0; k < 4; k++) {                  /* every knob, end to end, with the sound going */
                char x[20];
                app_key(6, 1);
                if (sound_page(t, p))
                    for (int i = 0; i < 100; i++) sound_turn(t, p, k, i < 50 ? 1 : -1), run(0.002), sound_knob_text(t, p, k, x), sound_knob_title(t, p, k, x);
                app_key(6, 0);
            }
        dood_t was = app_song.dood[t];
        static float a[13230], b2[13230];
        for (int i = 0; i < 2; i++) {                      /* the knobs come back from the song as they were */
            boot(), app_song.dood[t] = was, app_song_changed(), go(t), app_key(6, 1), run(0.3);
            memcpy(i ? b2 : a, L, sizeof a);
        }
        CHECK(!memcmp(a, b2, sizeof a), "%s sounds the same loaded again", DOODAD[ty].title);
        app_key(6, 0), boot();
    }
    printf("%d sounds\n", total);
    CHECK(sound_faults == 0, "no bad sums (%u)", sound_faults);
    printf("loudest single sound: %.3f\n", worst);
}
int main(int argc, char **argv)
{
    int all = argc < 2;
    if (all || !strcmp(argv[1], "logic")) t_song(), t_record(), t_scenes(), t_notes(), t_copy(), t_move(), t_faces(), t_doodads(), t_old(), t_shelf(), t_length(), t_clear(), t_new(), t_round(), t_play(), t_save();
    if (all || !strcmp(argv[1], "store")) t_pack(), t_room();
    if (all || !strcmp(argv[1], "screen")) t_screen();
    if (all || !strcmp(argv[1], "write")) t_write(), t_tunes();
    if (all || !strcmp(argv[1], "mixer")) t_mixer();
    if (all || !strcmp(argv[1], "heard1")) t_heard(0, 3);
    if (all || !strcmp(argv[1], "heard2")) t_heard(3, 6);
    if (all || !strcmp(argv[1], "heard3")) t_heard(6, NTYPE);
    if (all || !strcmp(argv[1], "sound")) t_sound();
    if (all || !strcmp(argv[1], "demo")) {
        boot(), app_add_demo(), idle(1500);
        for (int i = 0; i < 4; i++) {
            app_add_demo();
            app_song.ndood = (uint8_t)(i * 2 + 1), app_song.nscene = (uint8_t)(i + 1), app_song.nnote = 0;
            if (i & 1) song_add(&app_song, 0, 0, 0, 24, 0, 100), app_song.scene[0].repeats = 16;
            idle(1500);
        }
        tap(B_GLO), shot("build/t0.ppm"), step(EN_SELECT, -2), shot("build/t1.ppm"), step(EN_SELECT, -9), tap(B_SEL), tap(B_PLAY), run(1), tap(B_GLO), shot("build/t2.ppm");
        app_enc(EN_SELECT, 1), idle(60);
        FILE *mid = fopen("build/t3.ppm", "wb");
        fclose(mid), tap(B_SEQ), shot("build/t3.ppm"), step(EN_SELECT, 9), shot("build/t4.ppm"), tap(B_HOME), shot("build/t5.ppm"), tap(B_PLAY);
        boot(), song_demo(&app_song);
        CHECK(song_valid(&app_song), "the demo is valid");
        app_song_changed(), shot("build/s0.ppm"), step(EN_SELECT, 2), go(2), step(EN_ALGO, 4), shot("build/s1.ppm");
        go(0), step(EN_SELECT, 3), shot("build/s2.ppm"), step(EN_SELECT, -1), tap(B_HOME), shot("build/s3.ppm"), tap(B_HOME);
        go(3), idle(400), step(EN_ALGO, 1 + count_clip(app_view.scene, 3)), shot("build/s4.ppm");
        step(EN_ALGO, 4), shot("build/s5.ppm"), app_enc(EN_ALGO, 3), idle(120), shot("build/s6.ppm"), step(EN_ALGO, 9), shot("build/s7.ppm"), tap(B_HOME), app_song_changed();
        boot(), tap(B_LFO), shot("build/w0.ppm"), app_enc(EN_K2, 2), tap(B_SEL), idle(2000), shot("build/w1.ppm");
        go(1), tap(B_SEL), idle(2000), shot("build/w2.ppm"), go(2), tap(B_SEL), idle(2000), shot("build/w3.ppm");
        go(3), tap(B_SEL), tap(B_EDIT), idle(2000), shot("build/w4.ppm"), tap(B_LFO), shot("build/w5.ppm");
        tap(B_PLAY), run(9), wav("build/written.wav", 9 * 44100), tap(B_PLAY), idle(400), app_enc(EN_SELECT, 1), shot("build/w6.ppm");
        boot(), go(2), idle(3000), shot("build/w7.ppm");
        for (int st = 0; st < 5; st++) {                   /* each kind of tune over the other parts */
            boot(), dood_init(&app_song.dood[2], st & 1 ? D_TWANGER : D_CROONER), app_song_changed();
            for (int t = 0; t < 4; t++) app_song.scene[0].part[t].style = t == 2 ? (uint8_t)(write_styles(D_CROONER) - 4 + st) : 0, app_song.scene[0].part[t].seed = (uint8_t)(st * 31 + 9), write_part(&app_song, 0, t);
            char f[32];
            go(2), tap(B_LFO), snprintf(f, sizeof f, "build/u%d.ppm", st), shot(f), tap(B_PLAY), run(9);
            snprintf(f, sizeof f, "build/tune%d.wav", st), wav(f, 9 * 44100);
        }
        for (int n = 5; n < 9; n += 3) {                   /* the map with more doodads, a clip being copied */
            boot(), song_demo(&app_song);
            while (app_song.ndood < n) dood_init(&app_song.dood[app_song.ndood], app_song.ndood), song_add_dood(&app_song);
            app_song_changed(), go(3), tap(B_HOME), shot(n == 5 ? "build/m5.ppm" : "build/m8.ppm");
            tap(B_EDIT), tap(B_SEL), go(1), app_enc(EN_K1, -12), app_enc(EN_K2, -9), sound_hit[0] = 2, sound_hit[2] = 1.5f, shot(n == 5 ? "build/x5.ppm" : "build/x8.ppm");
            tap(B_SEQ), shot(n == 5 ? "build/y5.ppm" : "build/y8.ppm"), tap(B_EDIT), shot(n == 5 ? "build/z5.ppm" : "build/z8.ppm");
            tap(B_SAVE), step(EN_ALGO, 1), step(EN_SELECT, 1), shot(n == 5 ? "build/n5.ppm" : "build/n8.ppm");
        }
        for (int ty = 0; ty < NTYPE; ty++) {
            char f[32];
            boot(), dood_init(&app_song.dood[1], ty), sound_load(1), go(1), tap(B_SEL);
            sound_hit[1] = 0;
            snprintf(f, sizeof f, "build/d%d.ppm", ty), shot(f);
            app_key(6, 1), app_key(6, 0), app_frame(50);
            app_frame(50);
            FILE *o = fopen((snprintf(f, sizeof f, "build/h%d.ppm", ty), f), "wb");
            fprintf(o, "P6 240 240 255\n");
            for (int i = 0; i < SCR * SCR; i++) { int c = app_fb[i]; fputc((c >> 11) * 255 / 31, o), fputc((c >> 5 & 63) * 255 / 63, o), fputc((c & 31) * 255 / 31, o); }
            fclose(o);
        }
        boot(), song_demo(&app_song), app_song.ends = 1, app_song_changed(), tap(B_HOME), tap(B_PLAY);
        double pk = run(58);
        printf("demo peak %.3f, faults %u\n", pk, sound_faults);
        CHECK(pk > 0.1 && pk <= 1.0 && !sound_faults && !pl.on, "the demo plays to its end");
        wav("build/demo.wav", 58 * 44100);
    }
    printf("%d checks, %d failed\n", count, bad);
    return bad != 0;
}
