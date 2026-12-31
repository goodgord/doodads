/* SPDX-License-Identifier: GPL-3.0-only */
/* The manual's pictures and lists, made by the instrument itself so that they match it: manual OUT_DIR.
 * It plays the steps of web/manual.html's first song, and stops if one of them does not do what the manual says. */
#include "app.h"
#include "gfx.h"
#include "player.h"
#include "shelf.h"
#include "sound.h"
#include "write.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void must(int ok, const char *what, int line)
{
    if (!ok)
        printf("the manual is wrong: %s (line %d)\n", what, line), exit(1);
}
#define MUST(c) must(!!(c), #c, __LINE__)
static uint8_t kept[NSONG + 1][SONG_PACKED];
static uint32_t kept_n[NSONG + 1], at_n;
static int at_slot;
int store_size(int i) { return (int)kept_n[i]; }
const uint8_t *store_look(int i, uint32_t *n) { return (*n = kept_n[i]) ? kept[i] : 0; }
void store_begin(int i, uint32_t n) { at_slot = i, at_n = 0, (void)n; }
void store_put(const uint8_t *b, int n) { memcpy(&kept[at_slot][at_n], b, (size_t)n), at_n += (uint32_t)n; }
int store_end(void) { return kept_n[at_slot] = at_n, 1; }
void store_remove(int i) { kept_n[i] = 0; }
int store_move(int a, int b) { memcpy(kept[b], kept[a], kept_n[a]), kept_n[b] = kept_n[a], kept_n[a] = 0; return 1; }
static uint16_t fb[SCR * SCR];
void app_show(int x, int y, int w, int h, const uint16_t *px)
{
    for (int j = 0; j < h; j++)
        memcpy(&fb[(y + j) * SCR + x], px + j * SCR, (size_t)w * 2);
}
static const char *dir;
static void idle(int ms) { for (; ms > 0; ms -= 17) app_frame(17); }
static void tap(int b) { app_button(b, 1), app_button(b, 0), idle(50); }
static void step(int role, int n) { for (int i = 0; i < abs(n); i++) idle(300), app_enc(role, n > 0 ? 1 : -1); idle(300); }
static void doodad(int t)
{
    while (app_view.trk != t)
        idle(300), app_enc(EN_ALGO, (app_view.page == PG_CLIP ? 4 : 1) * (app_view.trk < t ? 1 : -1));
    idle(300);
}
static void run(double secs)
{
    static float l[128], r[128];
    static int frame;
    for (int n = (int)(secs * 44100); n > 0; n -= 128) {
        app_render(l, r, 128);
        if ((frame += 128) >= 735)
            frame -= 735, app_frame(17);
    }
}
static void shot(const char *name)                         /* the screen as it is now */
{
    char f[300];
    FILE *o;
    idle(100);
    snprintf(f, sizeof f, "%s/%s.ppm", dir, name);
    MUST((o = fopen(f, "wb")));
    fprintf(o, "P6 240 240 255\n");
    for (int i = 0; i < SCR * SCR; i++)
        fputc((fb[i] >> 11) * 255 / 31, o), fputc((fb[i] >> 5 & 63) * 255 / 63, o), fputc((fb[i] & 31) * 255 / 31, o);
    fclose(o);
}
static int notes(int sc, int t) { int n; song_clip(&app_song, sc, t, &n); return n; }
static void lists(void)
{
    char f[300], t[20];
    FILE *o;
    snprintf(f, sizeof f, "%s/lists.txt", dir);
    MUST((o = fopen(f, "w")));
    app_boot();
    for (int ty = 0; ty < NTYPE; ty++) {
        fprintf(o, "doodad\t%s\t%s %s\t%d %d %d\n", DOODAD[ty].title, DOODAD[ty].about[0], DOODAD[ty].about[1],
                (DOODAD[ty].rgb >> 11) * 255 / 31, (DOODAD[ty].rgb >> 5 & 63) * 255 / 63, (DOODAD[ty].rgb & 31) * 255 / 31);
        for (int i = 0; i < sound_presets(ty); i++)
            fprintf(o, "sound\t%s\n", sound_preset_title(ty, i));
        for (int i = 0; i < write_styles(ty); i++)
            fprintf(o, "style\t%s\n", write_style(ty, i));
        app_boot();
        dood_init(&app_song.dood[1], ty), sound_load(1);
        for (int p = 0; p < NPAGE; p++)
            if (sound_page(1, p)) {
                fprintf(o, "page\t%s", sound_page(1, p));
                for (int k = 0; k < 4; k++)
                    sound_knob_title(1, p, k, t), fprintf(o, "\t%s", t);
                fputc('\n', o);
            }
    }
    for (int i = 0; i < NDRUM_; i++)
        fprintf(o, "drum\t%s\n", sound_drum_title(i));
    for (int i = 1; i < NTITLE; i++)
        fprintf(o, "title\t%s\n", TITLE[i]);
    fclose(o);
}
int main(int argc, char **argv)
{
    char f[32];
    if (argc != 2)
        return 2;
    dir = argv[1];
    lists();
    /* the first song */
    app_start(11, -1), MUST(app_add_demo()), idle(300);
    tap(B_GLO), step(EN_SELECT, 3), tap(B_SEL);
    MUST(app_view.page == PG_CLIP && app_view.trk == 0 && app_song.ndood == 4 && app_song.nscene == 1);
    tap(B_LFO), shot("write-empty");
    tap(B_SEL), idle(2000);
    MUST(notes(0, 0) && app_song.scene[0].bars[0] == 4);
    shot("write-beat");
    tap(B_PLAY), MUST(pl.on && pl.loop), run(1);
    const uint8_t first = app_song.scene[0].part[0].seed;
    tap(B_SEL), MUST(app_song.scene[0].part[0].seed != first), tap(B_ARP), MUST(app_song.scene[0].part[0].seed == first);
    doodad(1), tap(B_SEL), run(0.5), MUST(notes(0, 1) && pl.on && app_view.page == PG_WRITE);
    doodad(3), tap(B_SEL), MUST(notes(0, 3)), run(0.5);
    tap(B_LFO), MUST(app_view.page == PG_CLIP), run(2);
    step(EN_ALGO, -1), MUST(app_view.trk == 2);
    app_button(B_REC, 1), app_button(B_REC, 0), MUST(pl.rec && !pl.countin);
    for (int i = 0; i < 8; i++)
        app_key((const int[]){7, 11, 14, 11, 16, 14, 11, 7}[i], 1), run(0.3), app_key((const int[]){7, 11, 14, 11, 16, 14, 11, 7}[i], 0), run(0.25);
    MUST(notes(0, 2) >= 7);
    shot("record");
    tap(B_REC), MUST(pl.on && !pl.rec);
    tap(B_PLAY), MUST(!pl.on), idle(2000);
    step(EN_ALGO, 3), idle(2000), MUST(app_view.trk == 2), shot("note");
    tap(B_HOME), MUST(app_view.page == PG_MAP), idle(2500);
    step(EN_K1, 2), MUST(app_song.scene[0].title == 2);    /* Verse */
    step(EN_SELECT, 1), shot("new-scene");
    tap(B_SEL), MUST(app_song.nscene == 2 && app_view.scene == 1);
    step(EN_K1, 1), MUST(app_song.scene[1].title == 3);    /* Chorus */
    step(EN_K2, 1), MUST(app_song.scene[1].repeats == 2);
    idle(2000), shot("two-scenes");
    /* the pages, with the demo song: here after the new one */
    MUST(app_add_demo()), idle(2500), MUST(app_view.page == PG_MAP), shot("home");
    step(EN_SELECT, 2), doodad(2), tap(B_SAVE), step(EN_SELECT, 1), idle(500), shot("copy"), tap(B_SEQ);
    tap(B_EDIT), MUST(app_view.page == PG_MIX), doodad(1), tap(B_SEL), idle(2500), shot("mixer"), tap(B_SEL), tap(B_EDIT), tap(B_HOME);
    idle(2500), doodad(3), idle(2000), shot("clip");
    tap(B_EDIT), MUST(app_view.page == PG_EDIT), shot("edit"), tap(B_EDIT);
    tap(B_LFO), tap(B_EDIT), MUST(app_view.page == PG_CHORDS), idle(2000), shot("chords"), tap(B_LFO);
    while (app_view.page != PG_PICK)
        idle(300), app_enc(EN_ALGO, 4);
    step(EN_ALGO, 6), shot("chooser"), tap(B_HOME);
    tap(B_GLO), MUST(app_view.page == PG_SONGS), step(EN_SELECT, -2), tap(B_SEQ), tap(B_SEQ), step(EN_SELECT, 3), step(EN_SELECT, -1);   /* (the first demo song goes) */
    MUST(shelf_count() == 2), idle(2500), shot("songs");
    for (int ty = 0; ty < NTYPE; ty++) {
        app_boot(), dood_init(&app_song.dood[1], ty), sound_load(1), doodad(1), tap(B_SEL), MUST(app_view.page == PG_PANEL);
        idle(1500), snprintf(f, sizeof f, "face%d", ty), shot(f);
    }
    return 0;
}
