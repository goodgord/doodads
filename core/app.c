/* SPDX-License-Identifier: GPL-3.0-only */
/* Controls and screens. The main screen shows one clip's piano roll with the edges of its neighbours round it. */
#include "app.h"
#include "gfx.h"
#include "player.h"
#include "shelf.h"
#include "sound.h"
#include "write.h"
#include <string.h>

uint16_t app_fb[SCR * SCR];
song_t app_song;
view_t app_view;
#define S (&app_song)
#define V app_view

static uint8_t oct[MAXD];                                  /* 0..6, 3: as printed */
static uint8_t btn[NB], opened[NB], sel_used;
static uint32_t now_ms, press_ms[NB], down_ms, changes, seen_moved, seen_edits;
static float cx, cy, px_;                                  /* where the camera is: doodad, scene; the chooser's place */
static char msg[40];
static uint32_t msg_until, knob_ms[4];
static uint32_t tick_left;                                 /* sample time to the next tick, 16.16 */
static uint32_t left;                                      /* samples of the last block not given out yet */
static int ghost, ghost_src;                               /* the empty place below the last scene is in view; what SEL copies */
static int pg_row, pick;                                   /* the doodad screen's page of knobs; the chooser's choice */
#define TI(tr) DOODAD[S->dood[tr].type]
static uint32_t remove_ms;                                 /* SEQ pressed once on the doodad screen: until when a second counts */
static struct { uint8_t on, pitch; uint16_t at; } nt;      /* the highlighted note in the clip in view */
static uint32_t nt_edit_ms, move_ms;                       /* the last turn of a run that one undo takes back, 0 none */
static uint32_t part_ms;                                   /* the same for the part writer's knobs */
static struct { uint8_t on, scene, trk; } carry;           /* the clip SAVE picked up, until SAVE puts a copy down */

static uint32_t kept, seen_changes, quiet_ms, boot_seed = 1;   /* changes as last written to the shelf */
static int tape_at;                                        /* the shelf's highlighted tape; the count is the blank one */
static float tape_cam;
static struct { uint8_t on, scene, trk; uint32_t changes, edits, ms; } grow;  /* a run of turns of the clip's length */
static uint8_t told;                                       /* where the songs are, said once */

/* ---- undo: the notes, scenes and doodads before the last change; undo again to redo ---- */
static struct { uint8_t have, nscene, ndood, key; uint16_t nnote; scene_t scene[NSCENE]; dood_t dood[MAXD]; note_t note[NNOTE]; } un;
static void remember(void)
{
    un.have = 1;
    nt_edit_ms = move_ms = part_ms = 0;
    un.key = S->key;
    un.nscene = S->nscene;
    un.ndood = S->ndood;
    un.nnote = S->nnote;
    memcpy(un.scene, S->scene, sizeof un.scene);
    memcpy(un.dood, S->dood, sizeof un.dood);
    memcpy(un.note, S->note, sizeof un.note);
}
static void say(const char *a, const char *b)
{
    size_t n = 0;
    for (; *a && n < sizeof msg - 1; a++)
        msg[n++] = *a;
    for (; *b && n < sizeof msg - 1; b++)
        msg[n++] = *b;
    msg[n] = 0;
    msg_until = now_ms + 1800;
}
static void look(int trk, int scene)
{
    if (trk != V.trk || scene != V.scene)
        nt.on = 0, part_ms = 0;
    V.trk = trk;
    V.scene = scene;
    V.oct = oct[trk];
    ghost = 0;
    remove_ms = 0;
    if (V.page != PG_PICK)
        pl.trk = (uint8_t)trk;
    if (!sound_page(trk, pg_row))
        pg_row = 0;
}
static void swap(void *a, void *b, size_t n)
{
    for (uint8_t *x = a, *y = b; n; n--, x++, y++) {
        uint8_t t = *x;
        *x = *y, *y = t;
    }
}
static void undo(void)
{
    int same;
    nt_edit_ms = move_ms = part_ms = 0;
    carry.on = 0;
    if (!un.have) {
        say("Nothing to undo", "");
        return;
    }
    same = un.ndood == S->ndood;
    for (int t = 0; t < S->ndood && same; t++)
        same = un.dood[t].type == S->dood[t].type;
    swap(S->note, un.note, sizeof un.note);                /* swapped, so undoing twice puts it back */
    swap(S->scene, un.scene, sizeof un.scene);
    swap(&S->nscene, &un.nscene, 1);
    swap(&S->key, &un.key, 1);
    swap(&S->nnote, &un.nnote, 2);
    if (same)                                              /* the sounds stay as they are now */
        memcpy(un.dood, S->dood, sizeof un.dood);
    else {
        player_stop();
        sound_solo = 0;
        for (int t = 0; t < S->ndood; t++)
            sound_drop(t);
        swap(S->dood, un.dood, sizeof un.dood);
        swap(&S->ndood, &un.ndood, 1);
        for (int t = 0; t < S->ndood; t++)
            sound_load(t);
    }
    if (pl.scene >= S->nscene || pl.next >= S->nscene)
        player_stop();
    look(V.trk < S->ndood ? V.trk : S->ndood - 1, V.scene < S->nscene ? V.scene : S->nscene - 1);
    nt.on = 0;
    changes++;
    say("Undone", "");
}
uint32_t app_changes(void) { return changes; }
void app_song_changed(void)
{
    if (!song_valid(S))
        song_new(S);
    player_init(S);
    sound_init(S);
    un.have = carry.on = 0;
    seen_moved = seen_edits = 0;
    tick_left = left = 0;
    memset(oct, 3, sizeof oct);
    V.page = PG_CLIP;
    nt.on = 0;
    pg_row = 0;
    look(0, 0);
    cx = cy = 0.0f;
}
/* ---- the shelf ---- */
static void keep(void)
{
    if (changes != kept)
        shelf_keep();
    kept = changes;
}
void app_keep(void) { keep(); }
static void deck_changed(void)                             /* another song is in the deck */
{
    kept = changes;
    app_song_changed();
    tape_at = shelf_index(shelf_cur);
}
void app_start(uint32_t seed, int slot)
{
    boot_seed = seed;
    shelf_boot(seed);
    if (slot >= 0)
        shelf_open(slot);
    deck_changed();
    tape_cam = (float)tape_at;
}
void app_boot(void) { app_start(boot_seed, -1); }
int app_add(const void *bytes, uint32_t n)
{
    int at;
    player_stop();
    keep();
    at = shelf_add(bytes, n, -1);
    if (!at || !shelf_open(at - 1))
        return 0;
    deck_changed();
    V.page = PG_MAP;
    return 1;
}
int app_add_demo(void)
{
    uint8_t w0, w1, c;
    uint16_t made;
    player_stop();
    keep();
    if (!shelf_new())
        return 0;
    w0 = S->word[0], w1 = S->word[1], c = S->colour, made = S->made;     /* (the demo song has no title of its own) */
    song_demo(S);
    S->word[0] = w0, S->word[1] = w1, S->colour = c, S->made = made;
    deck_changed();
    changes++;
    V.page = PG_MAP;
    return 1;
}
static void songs_open(void)
{
    if (pl.rec)
        player_rec(0);
    nt.on = carry.on = 0;
    V.page = PG_SONGS;
    tape_at = shelf_index(shelf_cur);
    tape_cam = (float)tape_at;
}
/* puts the highlighted tape in the deck, or a new song for the blank one; 0: no room */
static int tape_in(void)
{
    const int slot = tape_at < shelf_count() ? shelf_slot(tape_at) : -1;
    if (slot == shelf_cur)
        return 1;
    player_stop();
    keep();
    if (slot >= 0 ? !shelf_open(slot) : !shelf_new()) {
        say(slot >= 0 ? "This tape will not play" : "The shelf is full", "");
        return 0;
    }
    deck_changed();
    V.page = PG_SONGS;
    return 1;
}
/* a button on the shelf's page: 1 if that was all of it */
static int songs_button(int b)
{
    const int n = shelf_count(), slot = tape_at < n ? shelf_slot(tape_at) : -1;
    int at;
    char t[24];
    if (b != B_SEQ)
        remove_ms = 0;
    switch (b) {
    case B_SEL:
        sel_used = 1;
        if (tape_in())
            V.page = slot < 0 ? PG_CLIP : PG_MAP;
        return 1;
    case B_PLAY:
        if (slot < 0)
            return 1;
        if (slot == shelf_cur && pl.on)
            player_stop();
        else if (tape_in())
            player_song(0);
        return 1;
    case B_SAVE:
        if (slot < 0)
            return 1;
        keep();
        at = shelf_copy(slot);
        if (at) {
            tape_at = shelf_index(at - 1);
            say("Copied", "");
        } else
            say("The shelf is full", "");
        return 1;
    case B_SEQ:
        if (slot < 0)
            return 1;
        if (!remove_ms || now_ms > remove_ms) {
            remove_ms = now_ms + 2500;
            shelf_title(slot, t);
            say("SEQ again removes ", t);
            return 1;
        }
        remove_ms = 0;
        if (slot == shelf_cur)
            player_stop();
        else
            keep();
        {
            const int deck = slot == shelf_cur;
            at = tape_at;
            shelf_remove(slot);
            if (deck) {
                deck_changed();
                V.page = PG_SONGS;
            }
        }
        tape_at = at < shelf_count() ? at : shelf_count() - 1;
        say("Removed. ARP brings it back", "");
        return 1;
    case B_ARP:
        at = shelf_unremove();
        if (at) {
            tape_at = shelf_index(at - 1);
            say("It is back", "");
        } else
            say("Nothing to bring back", "");
        return 1;
    case B_GLO:
        V.page = PG_CLIP;
        return 1;
    case B_REC:
        return 1;
    default:
        return 0;
    }
}

static void go_scene(int sc)
{
    look(V.trk, sc);
    if (pl.on)
        player_goto(sc);
}
/* a new scene at the end: a copy of from, or empty (-1) */
static void new_scene(int from)
{
    char t[16];
    int to;
    if (from >= 0 && song_scene_empty(S, from))
        from = -1;
    remember();
    to = from < 0 ? song_add_scene(S) : song_copy_scene(S, from);
    if (to < 0) {
        say("The song is full", "");
        return;
    }
    changes++;
    go_scene(to);
    song_scene_title(S, to, t);
    if (!pl.on)                                            /* (playing: the line below the roll says what comes next) */
        say(from < 0 ? "New: " : "Copied to ", t);
}

/* ---- the highlighted note ---- */
static int nt_at(void) { return nt.on ? song_find(S, V.scene, V.trk, nt.at, nt.pitch) : -1; }
static void nt_pick(int i, int hear)
{
    nt.on = 1;
    nt.at = S->note[i].at;
    nt.pitch = S->note[i].pitch;
    nt_edit_ms = 0;
    if (hear)
        player_preview(V.trk, nt.pitch, S->note[i].vel);
}
/* the clip's notes that can be seen: the first is a, how many is the result (the list is in order of start) */
static int nt_count(int tr, int *a)
{
    int n, k = 0;
    *a = song_clip(S, V.scene, tr, &n);
    while (k < n && S->note[*a + k].at < S->scene[V.scene].bars[tr] * BAR)
        k++;
    return k;
}
static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void nt_turn(int k, int n)
{
    int i = nt_at(), kit = is_kit(S, V.trk), top = S->scene[V.scene].bars[V.trk] * BAR;
    if (i < 0 || (k == 2 && kit))
        return;
    if (!nt_edit_ms || (int32_t)(now_ms - nt_edit_ms) > 3000)         /* one undo takes back a whole run of turns */
        remember();
    nt_edit_ms = now_ms | 1;
    if (k == 0 || k == 1) {                                /* past any note already there, to the next free place */
        int q = S->quant == Q_OFF ? T16 / 4 : song_quant_ticks(S->quant), at = nt.at, p = nt.pitch, st = n > 0 ? 1 : -1;
        for (int left = n * st; left > 0;) {
            if (k == 0)
                p += st;
            else
                at = st > 0 ? at / q * q + q : (at - 1 + q) / q * q - q;
            if (p < 0 || p > (kit ? NDRUM_ - 1 : 127) || at < 0 || at >= top)
                break;
            if (song_find(S, V.scene, V.trk, at, p) >= 0)
                continue;
            song_change(S, song_find(S, V.scene, V.trk, nt.at, nt.pitch), at, p);
            nt.at = (uint16_t)at;
            nt.pitch = (uint8_t)p;
            left--;
        }
        i = nt_at();
        if (k == 0) {
            player_preview(V.trk, nt.pitch, S->note[i].vel);
            if (kit)
                say("", sound_drum_title(nt.pitch));
        }
    } else if (k == 2) {
        int q = T16 / 2, l = S->note[i].len;
        S->note[i].len = (uint16_t)lim((l + q / 2) / q * q + n * q, q, top);
    } else
        S->note[i].vel = (uint8_t)lim(S->note[i].vel + n * 4, 1, 127);
    changes++;
}

/* SAVE picks up the clip in view, and SAVE again puts a copy where you are by then */
static void carry_clip(void)
{
    char t[16];
    int n, from;
    nt.on = 0;
    if (!carry.on) {
        song_clip(S, V.scene, V.trk, &n);
        if (!n) {
            say("This clip is empty", "");
            return;
        }
        carry.on = 1;
        carry.scene = (uint8_t)V.scene;
        carry.trk = (uint8_t)V.trk;
        msg_until = now_ms;
        return;
    }
    if (carry.scene == V.scene && carry.trk == V.trk) {
        say("Move to another clip first", "");
        return;
    }
    if (is_kit(S, carry.trk) != is_kit(S, V.trk)) {
        say("Drums only copy to drums", "");
        return;
    }
    remember();
    from = song_copy_clip(S, carry.scene, carry.trk, V.scene, V.trk);
    carry.on = 0;
    if (!from) {
        say("The song is full", "");
        return;
    }
    changes++;
    song_scene_title(S, V.scene, t);
    say("Copied to ", t);
}

/* the highlighted scene up or down the song, with all its clips */
static void move_scene(int n)
{
    const int st = n > 0 ? 1 : -1;
    if (lim(V.scene + n, 0, S->nscene - 1) == V.scene)
        return;
    if (!move_ms || (int32_t)(now_ms - move_ms) > 3000)
        remember();
    move_ms = now_ms | 1;
    for (; n && V.scene + st >= 0 && V.scene + st < S->nscene; n -= st) {
        int a = st > 0 ? V.scene : V.scene - 1;
        song_swap_scene(S, a);
        player_swapped(a);
        if (carry.on && (carry.scene == a || carry.scene == a + 1))
            carry.scene = (uint8_t)(2 * a + 1 - carry.scene);
        V.scene += st;
    }
    changes++;
}

/* ---- the chooser: it plays its choice from the place after the last doodad ---- */
static int pick_types(uint8_t out[NTYPE])
{
    int n = 0;
    for (int i = 0; i < NTYPE; i++)
        if (sound_room(i))
            out[n++] = (uint8_t)i;
    return n;
}
static void pick_load(void)
{
    uint8_t ty[NTYPE];
    pick_types(ty);
    sound_drop(S->ndood);
    dood_init(&S->dood[S->ndood], ty[pick]);
    sound_load(S->ndood);
    oct[S->ndood] = 3;
}
static void pick_open(void)
{
    if (S->ndood >= MAXD) {
        say("Eight doodads is the most", "");
        return;
    }
    if (pl.rec)
        player_rec(0);
    V.page = PG_PICK;
    pick = 0;
    px_ = -0.6f;
    pl.trk = S->ndood;
    pick_load();
}
static void pick_close(void)
{
    sound_drop(S->ndood);
    V.page = PG_CLIP;
    look(V.trk, V.scene);
}
static void pick_add(void)
{
    const char *t = DOODAD[S->dood[S->ndood].type].title;
    int at = S->ndood;
    remember();
    song_add_dood(S);
    changes++;
    V.page = PG_CLIP;
    look(at, V.scene);
    say("Added ", t);
}
static void remove_doodad(void)
{
    int t = V.trk;
    if (S->ndood < 2) {
        say("A song keeps one doodad", "");
        return;
    }
    if (!remove_ms || now_ms > remove_ms) {
        remove_ms = now_ms + 2500;
        say("SEQ again removes ", DOODAD[S->dood[t].type].title);
        return;
    }
    remember();
    player_stop();
    for (int i = 0; i < S->ndood; i++)
        sound_drop(i);
    song_remove_dood(S, t);
    sound_solo = 0;
    for (int i = t; i + 1 < MAXD; i++)
        oct[i] = oct[i + 1];
    for (int i = 0; i < S->ndood; i++)
        sound_load(i);
    changes++;
    V.page = PG_CLIP;
    look(t < S->ndood ? t : S->ndood - 1, V.scene);
    nt.on = 0;
    cx = (float)V.trk;
    say("Removed. ARP brings it back", "");
}

/* ---- the part writer ---- */
static void write_new(void)                                /* a new version, in place of the clip */
{
    static uint8_t seed;
    part_t *p = &S->scene[V.scene].part[V.trk];
    const int chords = S->dood[V.trk].type == D_FISTFUL && S->dood[V.trk].knob[0] == 255;
    remember();
    p->style = (uint8_t)(write_style_of(S, V.scene, V.trk) + 1);
    seed = (uint8_t)(seed * 5 + 77 + (now_ms & 0xFC));     /* (one not heard just now) */
    p->seed = (uint8_t)(seed && seed != p->seed ? seed : p->seed % 255 + 1);
    if (!write_part(S, V.scene, V.trk)) {
        p->seed = un.scene[V.scene].part[V.trk].seed;
        say("The song is full", "");
        return;
    }
    if (chords) {                                          /* its keys play chords of the song's key, unless one was chosen */
        int hi, v = sound_knob(V.trk, 0, 0, &hi);
        sound_turn(V.trk, 0, 0, 16 - v);
    }
    changes++;
    say(TI(V.trk).title, " wrote a new part");
}
static void write_turn(int k, int n)
{
    scene_t *c = &S->scene[V.scene];
    part_t *p = &c->part[V.trk];
    const int own = write_own(S, V.scene, V.trk), chords = V.page == PG_CHORDS;
    int ok = 1;
    if (k == 3)
        return;
    if (!part_ms || (int32_t)(now_ms - part_ms) > 3000)
        remember();
    part_ms = now_ms | 1;
    if (!chords) {
        if (k == 0)
        {                                                  /* round and round */
            const int all = write_styles(S->dood[V.trk].type);
            p->style = (uint8_t)(((write_style_of(S, V.scene, V.trk) + n) % all + all) % all + 1);
        }
        else if (k == 1)
            p->busy = (uint8_t)lim(p->busy + n, 1, 8);
        else
            p->varied = (uint8_t)lim(p->varied + n, 0, 8);
        if (own)
            ok = write_again(S, V.scene, V.trk);
    } else {
        const int key = write_key(S) - 1;
        if (k == 0)
            S->key = (uint8_t)(((key / 2 + n) % 12 + 12) % 12 * 2 + (key & 1) + 1);
        else if (k == 1)
            S->key = (uint8_t)((key & ~1) + (n > 0) + 1);
        else
            c->prog = (uint8_t)lim(c->prog + n, 0, NPROG);
        ok = write_again(S, k == 2 ? V.scene : -1, -1);
    }
    changes++;
    if (!ok)
        say("The song is full", "");
}
/* zoomed in, the scene loops; zoomed out on the map, the song plays on. Recording always loops */
static void loop_or_song(void)
{
    if (pl.on && V.page != PG_SONGS)
        pl.loop = pl.rec || (V.page != PG_MAP && V.page != PG_MIX);
}
static void open_page(const char *title)
{
    if (V.page == PG_PICK || ghost)
        return;
    for (int p = 0; p < NPAGE; p++) {
        const char *t = sound_page(V.trk, p);
        if (t && !strcmp(t, title)) {
            pg_row = p;
            V.page = PG_PANEL;
            return;
        }
    }
    say("This doodad has no ", title);
}
static void all_levels(void)                               /* a mute or a solo changes what is heard of the others */
{
    for (int t = 0; t < S->ndood; t++)
        sound_level(t);
}
static void release(int b)
{
    int quick = now_ms - press_ms[b] <= 350;
    if ((b == B_HOME || b == B_EDIT) && opened[b] && !quick)
        V.page = V.page == PG_MIX ? PG_MAP : PG_CLIP;      /* a page held open closes; a tap leaves it open */
    if (b == B_SEL && quick && !sel_used) {                /* a tap, not held for a loud note */
        if (V.page == PG_MIX) {
            S->dood[V.trk].mix ^= 128;
            all_levels();
            changes++;
            say(TI(V.trk).title, S->dood[V.trk].mix & 128 ? " is muted" : " is on");
        } else if (V.page == PG_CLIP)
            V.page = PG_PANEL;
        else if (V.page == PG_PANEL)
            V.page = PG_CLIP;
        else if (V.page == PG_WRITE || V.page == PG_CHORDS)
            write_new();
    }
}
void app_button(int b, int down)
{
    if (b < 0 || b >= NB || btn[b] == down)
        return;
    btn[b] = (uint8_t)down;
    if (!down) {
        release(b);
        loop_or_song();
        return;
    }
    press_ms[b] = now_ms;
    if (b != B_SEQ)
        remove_ms = 0;
    if (b == B_SEL)
        sel_used = 0;
    if (ghost && b != B_SEL && b != B_SEQ) {
        look(V.trk, V.scene);
        if (b == B_SAVE)
            return;
    }
    if (V.page == PG_PICK && (b == B_REC || b == B_EDIT || b == B_ARP || b == B_GLO))
        pick_close();
    if (V.page == PG_SONGS && songs_button(b)) {
        loop_or_song();
        return;
    }
    switch (b) {
    case B_HOME:
    case B_EDIT: {
        if (b == B_EDIT && (V.page == PG_MAP || V.page == PG_MIX)) {      /* the song page's other half */
            opened[b] = V.page == PG_MAP;
            V.page = opened[b] ? PG_MIX : PG_MAP;
            carry.on = 0;
            break;
        }
        if (b == B_EDIT && (V.page == PG_WRITE || V.page == PG_CHORDS)) {
            opened[b] = 0;
            V.page = V.page == PG_WRITE ? PG_CHORDS : PG_WRITE;
            break;
        }
        int p = b == B_HOME ? PG_MAP : PG_EDIT;
        if (V.page == PG_PICK) {
            opened[b] = 0;
            pick_close();
            break;
        }
        opened[b] = V.page != p && !(b == B_HOME && V.page == PG_PANEL);
        if (p == PG_MAP && opened[b] && !told) {
            told = 1;
            say("EDIT: mixer    GLO: all songs", "");
        }
        V.page = opened[b] ? p : PG_CLIP;
        nt.on = 0;
        cx = (float)V.trk;
        cy = (float)V.scene;
        break;
    }
    case B_PLAY:
        if (pl.on)
            player_stop();
        else if (V.page == PG_MAP || V.page == PG_MIX) {
            player_song(V.scene);
            say(S->ends ? "Playing the song" : "Playing the song on a loop", "");
        } else {
            char t[16];
            song_scene_title(S, V.scene, t);
            player_loop(V.scene, 0);
            say("Looping ", t);
        }
        break;
    case B_REC:
        nt.on = 0;
        if (pl.on && pl.rec) {
            player_rec(0);
            say(V.page == PG_MAP || V.page == PG_MIX ? "Recording off" : "Recording off, still looping", "");
        } else {
            remember();
            if (pl.on)
                player_rec(1);
            else
                player_loop(V.scene, 1);
        }
        break;
    case B_OCTDN:
    case B_OCTUP:
        if (!is_kit(S, pl.trk)) {
            int o = lim(oct[pl.trk] + (b == B_OCTUP ? 1 : -1), 0, 6);
            oct[pl.trk] = (uint8_t)o;
            V.oct = o;
            say("Octave ", (const char *[]){"-3", "-2", "-1", "0", "+1", "+2", "+3"}[o]);
        }
        break;
    case B_ARP:
        undo();
        break;
    case B_SEL:
        if (ghost || V.page == PG_MAP || V.page == PG_PICK)
            sel_used = 1;
        if (ghost)
            new_scene(ghost_src);
        else if (V.page == PG_MAP)
            new_scene(V.scene);
        else if (V.page == PG_PICK)
            pick_add();
        break;
    case B_SEQ:                                            /* removes what is in front of you */
        if (carry.on) {
            carry.on = 0;
            say("Nothing copied", "");
        } else if (ghost)
            new_scene(-1);
        else if (V.page == PG_PANEL)
            remove_doodad();
        else if (V.page == PG_CLIP && nt_at() >= 0) {
            int i = nt_at(), a, n;
            remember();
            song_cut(S, i);
            changes++;
            n = nt_count(V.trk, &a);
            if (n)
                nt_pick(i < a + n ? i : a + n - 1, 0);
            else
                nt.on = 0;
            say("Note removed", "");
        } else if (V.page == PG_MIX) {
            sound_solo ^= (uint8_t)(1 << V.trk);
            all_levels();
            say(sound_solo >> V.trk & 1 ? "Solo: " : "Solo off: ", TI(V.trk).title);
        } else if (V.page == PG_EDIT || V.page == PG_CLIP || V.page == PG_WRITE || V.page == PG_CHORDS) {
            int n;
            song_clip(S, V.scene, V.trk, &n);
            if (!n) {
                say("This clip is empty", "");
                break;
            }
            if (!remove_ms || now_ms > remove_ms) {
                remove_ms = now_ms + 2500;
                say("SEQ again clears the clip", "");
                break;
            }
            remove_ms = 0;
            remember();
            song_clear(S, V.scene, V.trk);
            changes++;
            say("Clip cleared", "");
        } else if (V.page == PG_MAP) {                     /* the clip; then, once that is empty, its scene */
            static uint32_t cleared;                       /* changes as it was after a clip was cleared here */
            int n;
            song_clip(S, V.scene, V.trk, &n);
            if (n) {
                remember();
                song_clear(S, V.scene, V.trk);
                cleared = ++changes;
                say("Clip cleared. ARP brings it back", "");
                break;
            }
            if (S->nscene < 2) {
                say("This clip is empty", "");
                break;
            }
            if (!remove_ms || now_ms > remove_ms) {
                char t[16];
                remove_ms = now_ms + 2500;
                song_scene_title(S, V.scene, t);
                say("SEQ again removes ", t);
                break;
            }
            remove_ms = 0;
            if (cleared != changes || !un.have)            /* (straight after its clip was cleared, one ARP brings back both) */
                remember();
            player_stop();
            song_remove_scene(S, V.scene);
            changes++;
            look(V.trk, V.scene < S->nscene ? V.scene : S->nscene - 1);
            say("Removed. ARP brings it back", "");
        }
        break;
    case B_SAVE:
        if (V.page != PG_PICK && V.page != PG_PANEL && V.page != PG_MIX)
            carry_clip();
        break;
    case B_GLO:
        songs_open();
        break;
    case B_ENV:
        open_page("envelope");
        break;
    case B_LFO:
        if (V.page == PG_PICK)
            break;
        V.page = V.page == PG_WRITE || V.page == PG_CHORDS ? PG_CLIP : PG_WRITE;
        nt.on = carry.on = 0;
        cx = (float)V.trk;
        cy = (float)V.scene;
        break;
    case B_FX:
        open_page(is_kit(S, V.trk) ? "finish" : "space");
        break;
    default:
        break;
    }
    loop_or_song();
}

/* left and right. In a clip a slow turn goes through its notes, then on to the next doodad; a quick flick goes straight to
 * the next doodad, and a flick moves on by one however long it is */
static void sideways(int n)
{
    static uint32_t last, run;
    static int was, flicked;
    const int st = n > 0 ? 1 : -1;
    const uint32_t gap = now_ms - last;
    last = now_ms;
    run = gap < 90 && was == st ? run + (uint32_t)(n * st) : (uint32_t)(n * st);
    if (gap > 200 || was != st)
        flicked = 0;
    was = st;
    if (V.page == PG_PICK) {
        uint8_t ty[NTYPE];
        int c = pick_types(ty);
        if (pick + n < 0)
            pick_close();
        else if (lim(pick + n, 0, c - 1) != pick) {
            pick = lim(pick + n, 0, c - 1);
            pick_load();
        }
        return;
    }
    if (V.page == PG_SONGS)
        return;
    if (V.page != PG_CLIP || ghost || carry.on) {
        const int g = ghost, t = lim(V.trk + n, 0, S->ndood - 1);
        if (n > 0 && V.trk == S->ndood - 1 && gap > 200 && !g && !carry.on)
            pick_open();
        else if (t != V.trk) {
            look(t, V.scene);
            ghost = g;
        }
        return;
    }
    if (flicked && gap < 120)
        return;
    const int flick = run >= 4, from = V.trk;
    for (int i = flick ? 1 : n * st; i > 0; i--) {
        int a, c = nt_count(V.trk, &a), at = nt_at(), k = at < 0 ? -1 : at - a;   /* k: -1 the clip, 0.. its notes */
        if (st > 0 && k + 1 < c && !flick)
            nt_pick(a + k + 1, !pl.on);
        else if (st > 0) {
            if (V.trk + 1 < S->ndood)
                look(V.trk + 1, V.scene);
            else if (gap > 150)
                pick_open();
            break;
        } else if (k > 0 && !flick)
            nt_pick(a + k - 1, !pl.on);
        else if (k >= 0)
            nt.on = 0;
        else if (V.trk) {
            look(V.trk - 1, V.scene);
            c = nt_count(V.trk, &a);
            if (c && !flick)
                nt_pick(a + c - 1, !pl.on);
            break;
        }
    }
    flicked = flick || V.trk != from;                      /* turning on without a pause stops here */
}
static void updown(int n)
{
    const uint32_t gap = now_ms - down_ms;
    if (V.page == PG_PICK)
        return;
    if (V.page == PG_SONGS) {
        tape_at = lim(tape_at + n, 0, shelf_count());
        remove_ms = 0;
        return;
    }
    if (V.page == PG_PANEL) {
        for (int st = n > 0 ? 1 : -1, p = pg_row + st; p >= 0 && p < NPAGE; p += st)
            if (sound_page(V.trk, p)) {
                pg_row = p;
                break;
            }
        return;
    }
    if (n > 0)
        down_ms = now_ms;
    if (ghost) {
        if (n < 0)
            look(V.trk, V.scene);
        return;
    }
    int to = lim(V.scene + n, 0, S->nscene - 1);
    if (to != V.scene)
        go_scene(to);
    else if (n > 0 && (V.page == PG_CLIP || V.page == PG_WRITE || V.page == PG_MAP) && gap > 200 && !carry.on) {    /* the place for a new scene. Nothing is made until SEL or SEQ */
        if (S->nscene >= NSCENE)
            say("The song is full", "");
        else {
            nt.on = 0;
            ghost = 1;
            ghost_src = V.scene;
        }
    }
}
/* a longer clip's new bars repeat the ones it had. Each turn of a run starts again from the clip as it was before the run, so
 * turning back leaves nothing behind. Notes hidden past the end by a shorter length come back instead */
static void length_turn(int n)
{
    const int sc = V.scene, tr = V.trk;
    uint8_t *bars = &S->scene[sc].bars[tr];
    const int to = lim(*bars + n, 1, MAXBARS);
    const int own = write_own(S, sc, tr);
    int base, a, k, hidden = 0;
    if (to == *bars)
        return;
    if (!grow.on || grow.scene != sc || grow.trk != tr || grow.changes != changes || grow.edits != pl.edits)
        remember();
    base = un.scene[sc].bars[tr];
    song_clear(S, sc, tr);
    for (a = 0; a < un.nnote; a++) {
        const note_t *q = &un.note[a];
        if (q->scene == sc && q->trk == tr) {
            song_add(S, sc, tr, q->at, q->len, q->pitch, q->vel);
            hidden |= q->at >= base * BAR;
        }
    }
    *bars = (uint8_t)to;
    song_clip(S, sc, tr, &k);
    if (to > base && k && !hidden)
        say(song_repeat(S, sc, tr, base, to) ? "The new bars repeat the clip" : "No room to repeat the notes", "");
    if (own)
        write_stamp(S, sc, tr);
    changes++;
    grow.on = 1;
    grow.scene = (uint8_t)sc, grow.trk = (uint8_t)tr;
    grow.changes = changes, grow.edits = pl.edits, grow.ms = now_ms;
}
void app_enc(int role, int n)
{
    if (!n)
        return;
    remove_ms = 0;
    if (role == EN_ALGO)
        sideways(n);
    else if (role == EN_SELECT)
        updown(n);
    else if (V.page == PG_SONGS) {
        if (role >= EN_K1 && role <= EN_K4 && tape_at < shelf_count()) {
            const int slot = shelf_slot(tape_at);
            shelf_turn(slot, role - EN_K1, n);
            changes += slot == shelf_cur;
        }
    }
    else if (role == EN_PRESET) {
        int t = pl.trk;
        dood_t *d = &S->dood[t];
        int p = lim(d->preset + n, 0, sound_presets(d->type) - 1), lv = d->level, mix = d->mix;
        dood_init(d, d->type);
        d->preset = (uint8_t)p;
        d->level = (uint8_t)lv;
        d->mix = (uint8_t)mix;
        sound_load(t);
        if (t < S->ndood)
            changes++;
        if (V.page != PG_PANEL && V.page != PG_PICK)
            say(is_kit(S, t) ? "Kit: " : "Sound: ", sound_preset_title(d->type, d->preset));
    } else if (role >= EN_K1 && role <= EN_K4 && V.page != PG_PICK) {
        int k = role - EN_K1;
        scene_t *c = &S->scene[V.scene];
        knob_ms[k] = now_ms + 1200;
        if (ghost) {
            if (k == 0)
                ghost_src = lim(ghost_src + n, 0, S->nscene - 1);
            return;
        }
        if (V.page == PG_CLIP && nt_at() >= 0) {
            nt_turn(k, n);
            return;
        }
        if (V.page == PG_CLIP && k == 0) {
            length_turn(n);
            return;
        }
        if (V.page == PG_WRITE || V.page == PG_CHORDS) {
            write_turn(k, n);
            return;
        }
        changes++;
        if (V.page == PG_MIX)
            sound_mix_turn(V.trk, k, n);
        else if (V.page == PG_EDIT)
            sound_turn(V.trk, 0, k, n);
        else if (V.page == PG_PANEL)
            sound_turn(V.trk, pg_row, k, n);
        else if (V.page == PG_CLIP) {
            if (k == 1)
                S->quant = (uint8_t)lim(S->quant + n, 0, NQ - 1);
            else if (k == 2) {
                S->dood[V.trk].level = (uint8_t)lim(S->dood[V.trk].level + n * 3, 0, 127);
                sound_level(V.trk);
            }
        } else {
            if (k == 0)
                c->title = (uint8_t)lim(c->title + n, 0, NTITLE - 1);
            else if (k == 1)
                c->repeats = (uint8_t)lim(c->repeats + n, 1, 16);
            else if (k == 2)
                S->tempo = (uint16_t)lim(S->tempo + n * 10, 400, 2400);
            else
                move_scene(n);
        }
    }
}
static void say_silent(int t)
{
    say(S->dood[t].mix & 128 ? "Muted in the mixer" : "Another doodad is soloed", "");
}
/* the keys: a white key's place for the kit's eleven sounds; else notes from F3 */
static int drum_of(int k)
{
    static const int8_t W[NKEY] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7, -1, 8, -1, 9, -1, 10};
    return k < 19 ? W[k] : -1;
}
void app_key(int k, int down)
{
    if (k < 0 || k >= NKEY)
        return;
    if (!down) {
        player_key(k, 0, 0, 0);
        return;
    }
    int kit = is_kit(S, pl.trk), vel = btn[B_SEL] ? 122 : 96, p = kit ? drum_of(k) : 53 + k + (oct[pl.trk] - 3) * 12;
    sel_used = 1;
    if (p < 0 || p > 127)
        return;
    player_key(k, 1, p, vel);
    if (!sound_audible(pl.trk)) {
        say_silent(pl.trk);
        return;
    }
    if (kit) {
        sound_drum_sel = (uint8_t)p;
        if (V.page == PG_CLIP || V.page == PG_EDIT)
            say("", sound_drum_title(p));
    }
}

/* in blocks of one size: LOOM counts its effects' tails in blocks. A note starts at most a block (1.5 ms) early */
#define BLK 64u
void app_render(float *l, float *r, uint32_t n)
{
    static float bl[BLK], br[BLK];
    for (; n; n--, left--) {
        if (!left) {
            while (tick_left < BLK << 16) {
                player_tick();
                /* samples in a tick, 16.16: 44100 * 60 / (bpm * 96) */
                tick_left += (uint32_t)((uint64_t)44100u * 600u * 65536u / ((uint32_t)S->tempo * PPQ));
            }
            tick_left -= BLK << 16;
            sound_render(bl, br, BLK);
            left = BLK;
        }
        *l++ = bl[BLK - left];
        *r++ = br[BLK - left];
    }
}

/* ================================================================ screen === */
/* the ticks since the scene began and the place in one of its clips, -1 when it is not playing */
static int place(int sc, int tr)
{
    if (!pl.on || pl.countin || pl.scene != sc || !pl.pos)
        return -1;
    return (pl.pos - 1) % (S->scene[sc].bars[tr] * BAR);
}
static int len_seen(int sc, int tr)
{
    return grow.on && grow.changes == changes && sc == grow.scene && tr == grow.trk && now_ms - grow.ms < 1500;
}
static int first_bar(int sc, int tr)                       /* four bars at most are in view: the ones being played */
{
    int p = place(sc, tr);
    if (nt.on && sc == V.scene && tr == V.trk)             /* (or the ones round the highlighted note) */
        return nt.at / BAR / 4 * 4;
    if (len_seen(sc, tr))                                  /* (or the last ones, as its length is turned) */
        return (S->scene[sc].bars[tr] - 1) / 4 * 4;
    return p < 0 ? 0 : p / BAR / 4 * 4;
}
static void pitches(int sc, int tr, int *lo, int *rows)
{
    int n, a = song_clip(S, sc, tr, &n), l = 127, h = 0;
    if (is_kit(S, tr)) {
        *lo = 0;
        *rows = 11;
        return;
    }
    for (int i = a; i < a + n; i++) {
        l = S->note[i].pitch < l ? S->note[i].pitch : l;
        h = S->note[i].pitch > h ? S->note[i].pitch : h;
    }
    for (int k = 0; k < NKEY; k++)                         /* keys going down now are kept in view too */
        if (held[k].on && held[k].trk == tr && sc == V.scene) {
            l = held[k].pitch < l ? held[k].pitch : l;
            h = held[k].pitch > h ? held[k].pitch : h;
        }
    if (l > h)
        l = 53 + (oct[tr] - 3) * 12, h = l + 15;
    *rows = h - l + 3 < 16 ? 16 : h - l + 3;
    *lo = (l + h - *rows + 1) / 2;
}
static void a_note(int x, int y, int w, int h, int at, int ln, int row, int rows, int from, int span, uint16_t c)
{
    int x0 = x + (at - from) * w / span, x1 = x + (at + ln - from) * w / span;
    int y0 = y + h - (row + 1) * h / rows, y1 = y + h - row * h / rows, big = h > 60;
    if (at + ln <= from || at >= from + span)
        return;
    if (x0 < x)
        x0 = x;
    if (x1 > x + w)
        x1 = x + w;
    int nw = x1 - x0 - (big ? 1 : 0), nh = y1 - y0 - (big ? 1 : 0);
    rect(x0, y0, nw < 1 ? 1 : nw, nh < 1 ? 1 : nh, c);
}
static void roll(int sc, int tr, int x, int y, int w, int h, int main)
{
    const int bars = S->scene[sc].bars[tr], fb = first_bar(sc, tr), shown = bars - fb < 4 ? bars - fb : 4;
    const int kit = is_kit(S, tr);
    const uint16_t rgb = DOODAD[S->dood[tr].type].rgb;
    const int from = fb * BAR, span = shown * BAR, p = place(sc, tr);
    int lo, rows, n, a = song_clip(S, sc, tr, &n), sx0 = qx0, sy0 = qy0, sx1 = qx1, sy1 = qy1;
    if (x >= qx1 || y >= qy1 || x + w <= qx0 || y + h <= qy0)
        return;
    clip(x > qx0 ? x : qx0, y > qy0 ? y : qy0, x + w < qx1 ? x + w : qx1, y + h < qy1 ? y + h : qy1);
    pitches(sc, tr, &lo, &rows);
    rect(x, y, w, h, main ? C(0x1B, 0x3A, 0x75) : C(0x13, 0x28, 0x50));
    if (h > 60) {
        for (int i = 0; i < rows; i++)
            if (!kit ? 0x54A >> ((lo + i) % 12) & 1 : i & 1) {
                int y0 = y + h - (i + 1) * h / rows;
                rect(x, y0, w, y + h - i * h / rows - y0, main ? C(0x16, 0x30, 0x62) : C(0x10, 0x22, 0x45));
            }
        for (int b = 1; b < shown * 4; b++)
            rect(x + b * w / (shown * 4), y, 1, h,
                 b % 4 ? (main ? C(0x25, 0x48, 0x8A) : C(0x1A, 0x34, 0x64)) : (main ? C(0x4A, 0x72, 0xBD) : C(0x2C, 0x48, 0x80)));
    }
    for (int i = a; i < a + n; i++) {
        const note_t *q = &S->note[i];
        int hot;
        if (q->at >= bars * BAR)
            continue;
        hot = p >= 0 && (p - q->at + bars * BAR) % (bars * BAR) < q->len;
        a_note(x, y, w, h, q->at, q->len, q->pitch - lo, rows, from, span, hot ? WHITE : rgb);
        if (q->at + q->len > bars * BAR && h > 60)         /* a note held over the end carries on at the start */
            a_note(x, y, w, h, 0, q->at + q->len - bars * BAR, q->pitch - lo, rows, from, span, hot ? WHITE : rgb);
    }
    if (main && h > 60)
        for (int k = 0; k < NKEY; k++)
            if (held[k].on && held[k].trk == tr) {
                int row = held[k].pitch - lo;
                if (held[k].rec && held[k].scene == sc && !kit)
                    a_note(x, y, w, h, held[k].at, (int)(pl.clock - held[k].t0) + 6, row, rows, from, span, RED);
                rect(x, y + h - (row + 1) * h / rows, 4, h / rows, WHITE);
            }
    if (main && h > 60 && nt.on) {                         /* the highlighted note: a frame, and a line down to its start */
        int i = song_find(S, sc, tr, nt.at, nt.pitch), row = nt.pitch - lo;
        if (i >= 0) {
            int x0 = x + (nt.at - from) * w / span, x1 = x + (nt.at + S->note[i].len - from) * w / span;
            int y0 = y + h - (row + 1) * h / rows, y1 = y + h - row * h / rows;
            x1 = x1 > x + w ? x + w : x1 < x0 + 4 ? x0 + 4 : x1;
            rect(x0, y, 1, h, C(0x9D, 0xB8, 0xEA));
            rect(x0, y0, x1 - x0, y1 - y0, mix(rgb, WHITE, now_ms / 250 & 1 ? 0.8f : 0.35f));
            box(x0 - 2, y0 - 2, x1 - x0 + 4, y1 - y0 + 4, WHITE);
        }
    }
    if (p >= from && p < from + span)
        rect(x + (p - from) * w / span, y, 1, h, main && pl.rec ? RED : WHITE);
    clip(sx0, sy0, sx1, sy1);
}

enum { PX = 26, PY = 38, PW = 188, PH = 136, SX = 192, SY_ = 140 };
static void chip(int x, int y, const char *s, uint16_t c)
{
    int w = len(s) * 6 + 6;
    rect(x - w / 2, y, w, 12, BACK);
    centre(x, y, s, c);
}
static void arrow(int x, int y, int up)
{
    for (int i = 0; i < 4; i++)
        rect(x - i, up ? y + i : y + 3 - i, 1 + 2 * i, 1, WHITE);
}
static void side(int x, int y, const char *s, uint16_t c)
{
    int w = len(s) * 6 + 6;
    rect(x, y - w / 2, 12, w, BACK);
    upward(x, y, s, c);
}
static void draw_clip(void)
{
    char t[40], u[16];
    float dx = (float)V.trk - cx, dy = (float)(V.scene + ghost) - cy;
    int still = dx * dx + dy * dy < 0.0004f;
    cx = still ? (float)V.trk : cx + dx * 0.22f;
    cy = still ? (float)(V.scene + ghost) : cy + dy * 0.22f;
    clip(0, 18, SCR, 194);
    for (int sc = (int)cy - 1; sc <= (int)cy + 2; sc++)
        for (int tr = (int)cx - 1; tr <= (int)cx + 2; tr++) {
            int x = PX + (int)(((float)tr - cx) * SX + 192.5f) - 192, y = PY + (int)(((float)sc - cy) * SY_ + 4480.5f) - 4480, n;
            if (sc < 0 || tr < 0 || sc >= S->nscene || tr >= S->ndood)
                continue;
            roll(sc, tr, x, y, PW, PH, sc == V.scene && tr == V.trk);
            song_clip(S, sc, tr, &n);
            if (!n && sc == V.scene && tr == V.trk && !pl.rec && !ghost)
            {
                const int wr = V.page == PG_WRITE || V.page == PG_CHORDS;
                centre(x + PW / 2, y + PH / 2 - 14, wr ? "SEL writes a part here" : "Empty. Press REC and play,", C(0x9D, 0xB8, 0xEA));
                if (!wr)
                    centre(x + PW / 2, y + PH / 2 + 2, "or LFO to have a part written", C(0x9D, 0xB8, 0xEA));
            }
        }
    {                                                      /* the place for a new scene */
        int y = PY + (int)(((float)S->nscene - cy) * SY_ + 4480.5f) - 4480;
        if (y < 194 && S->nscene < NSCENE && (ghost || !still || !song_scene_empty(S, V.scene))) {
            rect(PX, y, PW, PH, C(0x14, 0x17, 0x1E));
            for (int i = 0; i < PW; i += 8)
                rect(PX + i, y, 4, 1, GREY), rect(PX + i, y + PH - 1, 4, 1, GREY);
            for (int i = 0; i < PH; i += 8)
                rect(PX, y + i, 1, 4, GREY), rect(PX + PW - 1, y + i, 1, 4, GREY);
            song_scene_title(S, ghost ? ghost_src : S->nscene - 1, u);
            centre_big(120, y + 14, "New scene?", WHITE);
            join(t, "SEL  copy ", u);
            centre(120, y + 46, t, WHITE);
            centre(120, y + 64, "SEQ  start empty", WHITE);
            centre(120, y + 96, "Turn back up to cancel", GREY);
        }
    }
    if (still && ghost) {
        song_scene_title(S, V.scene, u);
        join(t, "  ", u);
        chip(120, 21, t, WHITE);
        arrow(120 - len(t) * 3 + 4, 25, 1);
    } else if (still) {
        if (V.trk)
            side(5, 106, TI(V.trk - 1).title, TI(V.trk - 1).rgb);
        if (V.trk < S->ndood - 1)
            side(223, 106, TI(V.trk + 1).title, TI(V.trk + 1).rgb);
        else if (S->ndood < MAXD)
            side(223, 106, "+ doodad", GREY);
        if (V.scene) {
            song_scene_title(S, V.scene - 1, u);
            join(t, "  ", u);
            chip(120, 21, t, WHITE);
            arrow(120 - len(t) * 3 + 4, 25, 1);
        }
        if (V.scene < S->nscene - 1) {
            song_scene_title(S, V.scene + 1, u);
            join(t, "  ", u);
            chip(120, 180, t, WHITE);
            arrow(120 - len(t) * 3 + 4, 184, 0);
        } else if (!song_scene_empty(S, V.scene) && S->nscene < NSCENE)
            chip(120, 180, "+ new scene", GREY);
    }
    if (pl.countin) {
        char d[2] = {(char)('0' + (pl.countin + PPQ - 1) / PPQ), 0};
        rect(104, 90, 32, 32, BACK);
        text(116, 98, d, RED, 1);
    }
    clip(0, 0, SCR, SCR);
}
static void draw_map(void)
{
    char t[24], u[8];
    const int all = S->nscene + (S->nscene < NSCENE), at = V.scene + ghost;      /* with the place for a new scene */
    int top = at > 3 ? at - 3 : 0;
    if (top > all - 5)
        top = all > 5 ? all - 5 : 0;
    const int pitch = S->ndood < 5 ? 45 : 180 / S->ndood, w = pitch - 3;
    for (int tr = 0; tr < S->ndood; tr++) {
        int n = 0;
        for (const char *q = TI(tr).title; q[n] && n < (S->ndood > 4 ? w / 6 : 7); n++)   /* (the highlighted one is given in full above) */
            t[n] = q[n];
        t[n] = 0;
        centre(60 + tr * pitch + w / 2, 18, t, sound_audible(tr) ? TI(tr).rgb : DIM);
        if (!sound_audible(tr))
            rect(60 + tr * pitch + w / 2 - n * 3, 24, n * 6, 1, GREY);
    }
    for (int i = 0; i < 5 && top + i < all; i++) {
        int sc = top + i, y = 32 + i * 32;
        if (sc == S->nscene) {
            const int wide = S->ndood < 4 ? 177 : S->ndood * pitch - 3, mid = 60 + wide / 2;
            const uint16_t c = ghost ? WHITE : GREY;
            for (int k = 0; k < wide; k += 8)
                rect(60 + k, y, wide - k < 4 ? wide - k : 4, 1, c), rect(60 + k, y + 27, wide - k < 4 ? wide - k : 4, 1, c);
            for (int k = 0; k < 28; k += 8)
                rect(60, y + k, 1, 4, c), rect(59 + wide, y + k, 1, 4, c);
            if (ghost) {
                text(2, y + 2, "New?", WHITE, 0);
                song_scene_title(S, ghost_src, t);
                char s[32];
                join(s, "SEL  copy ", t);
                centre(mid, y + 2, s, WHITE), centre(mid, y + 14, "SEQ  start empty", WHITE);
            } else
                centre(mid, y + 8, "+ new scene", GREY);
            continue;
        }
        song_scene_title(S, sc, t);
        text(2, y + 2, t, sc == at ? WHITE : GREY, 0);
        if (S->scene[sc].repeats > 1) {
            number(u, S->scene[sc].repeats);
            join(t, "x", u);
            text(2, y + 15, t, GREY, 0);
        }
        for (int tr = 0; tr < S->ndood; tr++) {
            int here = sc == at && tr == V.trk;
            int put = here && carry.on && is_kit(S, carry.trk) == is_kit(S, tr);   /* what SAVE would put here */
            roll(put ? carry.scene : sc, put ? carry.trk : tr, 60 + tr * pitch, y, w, 28, here);
            if (carry.on && sc == carry.scene && tr == carry.trk)
                box(59 + tr * pitch, y - 1, w + 2, 30, TI(tr).rgb);
            if (here)
                box(59 + tr * pitch, y - 1, w + 2, 30, WHITE);
        }
    }
}
static void cell(int k, const char *a, const char *b, int v, int hi, uint16_t c)
{
    int x = k * 60;
    centre(x + 30, 206, a, GREY);
    if (b)
        centre(x + 30, 219, b, WHITE);
    if (hi > 0) {
        rect(x + 8, 234, 44, 3, DIM);
        rect(x + 8, 234, v * 44 / hi, 3, c);
    }
}
static void draw_strip(void)
{
    char t[20], u[20];
    uint16_t c = TI(V.trk).rgb;
    scene_t *q = &S->scene[V.scene];
    rect(0, 205, SCR, 35, C(0x1C, 0x1C, 0x1C));
    if (ghost) {
        song_scene_title(S, ghost_src, t);
        cell(0, "copy of", t, 0, 0, c);
    } else if (V.page == PG_CLIP && nt_at() >= 0) {        /* the highlighted note */
        static const char *const PC[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const note_t *m = &S->note[nt_at()];
        int six = m->at / T16;
        if (is_kit(S, V.trk))
            cell(0, "drum", sound_drum_title(m->pitch), 0, 0, c);
        else {
            number(u, lim(m->pitch / 12 - 1, 0, 9));
            join(t, PC[m->pitch % 12], u);
            cell(0, "pitch", t, 0, 0, c);
        }
        number(u, six / 16 + 1), join(t, u, "."), number(u, six / 4 % 4 + 1), join(t, t, "");
        join(t + len(t), u, "."), number(u, six % 4 + 1), join(t + len(t), u, m->at % T16 ? "+" : "");
        cell(1, "start", t, 0, 0, c);
        if (!is_kit(S, V.trk)) {                           /* in sixteenths, to a half */
            int h = (m->len + T16 / 4) / (T16 / 2);
            number(u, h / 2), join(t, u, h & 1 ? ".5" : "");
            cell(2, "length", t, 0, 0, c);
        }
        number(t, m->vel);
        cell(3, "loudness", t, m->vel, 127, c);
    } else if (V.page == PG_EDIT) {
        for (int k = 0; k < 4; k++) {
            int hi, v = sound_knob(V.trk, 0, k, &hi);
            sound_knob_text(V.trk, 0, k, t);
            sound_knob_title(V.trk, 0, k, u);
            t[9] = 0;
            cell(k, u, t, v, hi, (int32_t)(knob_ms[k] - now_ms) > 0 ? WHITE : c);
        }
    } else if (V.page == PG_WRITE) {
        const part_t *p = &q->part[V.trk];
        cell(0, "style", write_style(S->dood[V.trk].type, write_style_of(S, V.scene, V.trk)), 0, 0, c);
        number(t, p->busy), cell(1, "busy", t, lim(p->busy, 0, 8), 8, c);
        number(t, p->varied), cell(2, "varied", t, lim(p->varied, 0, 8), 8, c);
        cell(3, "EDIT", "chords", 0, 0, c);
    } else if (V.page == PG_CHORDS) {
        char k[12], *b = k;
        write_key_text(write_key(S), k);
        while (*b != ' ')
            b++;
        *b++ = 0;
        cell(0, "key", k, 0, 0, c), cell(1, "scale", b, 0, 0, c);
        number(u, q->prog), join(t, u, " of "), number(u, NPROG), join(t + len(t), u, "");
        cell(2, "chords", q->prog ? t : "as played", 0, 0, c);
        cell(3, "EDIT", "style", 0, 0, c);
    } else if (V.page == PG_CLIP) {
        static const char *const QT[NQ] = {"1/16", "1/8", "1/8 trip", "off"};
        number(u, q->bars[V.trk]);
        join(t, u, q->bars[V.trk] == 1 ? " bar" : " bars");
        cell(0, "length", t, q->bars[V.trk], MAXBARS, c);
        cell(1, "timing", QT[S->quant], 0, 0, c);
        number(t, S->dood[V.trk].level);
        cell(2, "level", t, S->dood[V.trk].level, 127, c);
        cell(3, "EDIT", "sound", 0, 0, c);
    } else {
        cell(0, "title", q->title ? TITLE[q->title] : "number", 0, 0, c);
        number(u, q->repeats);
        join(t, "x", u);
        cell(1, "repeats", t, 0, 0, c);
        number(t, S->tempo / 10);
        cell(2, "tempo", t, 0, 0, c);
        number(u, V.scene + 1), join(t, u, " of "), number(u, S->nscene), join(t + len(t), u, "");
        cell(3, "move", t, 0, 0, c);
    }
}
static void playing(int x, int y)
{
    if (pl.on && pl.rec)
        rect(x, y, 8, 8, RED);
    else if (pl.on)
        for (int i = 0; i < 9; i++)
            rect(x + i, y + i / 2, 1, 9 - i / 2 * 2, WHITE);
}
static void draw_head(void)
{
    char t[40], u[16];
    int x = 4;
    playing(5, 4);
    x = pl.on ? 18 : 4;
    if (V.page == PG_MAP)
    {
        char s[24];
        shelf_tape(shelf_cur), shelf_title(shelf_cur, s);
        text(x, 0, s, WHITE, 1);
    }
    else
        text(x, 0, TI(V.trk).title, TI(V.trk).rgb, 1);
    song_scene_title(S, V.scene, t);
    if (V.page == PG_MAP) {
        text(236 - len(TI(V.trk).title) * 6, 2, TI(V.trk).title, TI(V.trk).rgb, 0);
        return;
    }
    if (ghost)
        join(t, "", "");
    else if (V.page != PG_MAP) {
        int b = S->scene[V.scene].bars[V.trk], n;
        char *p = t + len(t);
        song_clip(S, V.scene, V.trk, &n);
        join(p, "  ", "");
        p += 2;
        if (b > 4 && (nt.on || place(V.scene, V.trk) >= 0 || len_seen(V.scene, V.trk))) {         /* which four bars are in view */
            int f = first_bar(V.scene, V.trk);
            number(u, f + 1);
            join(p, u, "-");
            p += len(p);
            number(u, f + 4 > b ? b : f + 4);
            join(p, u, " of ");
            p += len(p);
            number(p, b);
        } else {
            number(u, b);
            join(p, u, b == 1 ? " bar" : " bars");
        }
    }
    text(236 - len(t) * 6, 2, t, WHITE, 0);
}
/* ---- the doodad screen, and the chooser ---- */
static void face_of(face_t *q, int t, int page)            /* what a doodad's faceplate shows */
{
    char u[8];
    q->type = S->dood[t].type;
    q->page = page;
    q->row = q->rows = 0;
    for (int p = 0; p < NPAGE; p++)
        if (sound_page(t, p))
            q->row += p < page, q->rows++;
    join(q->title, sound_page(t, page), "");
    if (is_kit(S, t) && (page == 1 || page == 2))
        join(q->title, sound_drum_title(sound_drum_sel), page == 2 ? " mix" : "");
    for (int k = 0; k < 4; k++) {
        int hi, v = sound_knob(t, page, k, &hi);
        q->has[k] = sound_has(t, page, k);
        q->f[k] = hi > 0 ? (float)v / (float)hi : 0.0f;
        q->hot[k] = (int32_t)(knob_ms[k] - now_ms) > 0;
        sound_knob_title(t, page, k, q->label[k]);
        sound_knob_text(t, page, k, q->value[k]);
        q->value[k][9] = 0;
    }
    for (int k = 0; k < 4; k++) {
        int hi, v = sound_knob(t, 0, k, &hi);
        q->main[k] = hi > 0 ? (float)v / (float)hi : 0.0f;
    }
    q->preset = sound_preset_title(q->type, S->dood[t].preset);
    number(u, S->dood[t].preset + 1), join(q->count, u, "/"), number(u, sound_presets(q->type)), join(q->count + len(q->count), u, "");
    q->msg = (int32_t)(msg_until - now_ms) > 0 ? msg : 0;
    q->hit = sound_hit[t] > 1.0f ? 1.0f : sound_hit[t];
    q->last = is_kit(S, t) && q->hit < 0.03f ? sound_drum_sel : sound_last[t];
    q->t = now_ms;
}
static void draw_panel(void)
{
    static face_t q;
    cx = (float)V.trk;
    cy = (float)V.scene;
    face_of(&q, V.trk, pg_row);
    face(&q);
}
/* the chooser's faceplates, made smaller. The one in the middle is drawn afresh each frame. The others stay as they were */
#define PLATE 152
#define NTHUMB 4
static uint16_t thumb[NTHUMB][PLATE * PLATE];
static uint32_t wood;                                      /* not 0: thumb holds the shelf's wood (1) or the mixer's panel instead */
_Static_assert(sizeof thumb >= 173 * SCR * 2, "the wood fits");
static int8_t thumb_of[NTHUMB];                            /* the type in each, and 1 more */
static void shrink(uint16_t *to)                           /* app_fb to PLATE square: each pixel the mean of what it covers */
{
    static uint8_t at[PLATE], w[PLATE][3];
    if (!w[0][0])
        for (int i = 0; i < PLATE; i++) {
            const int a = i * SCR, b = a + SCR;            /* in 1/PLATE of a pixel */
            int left = 256;
            at[i] = (uint8_t)(a / PLATE);
            for (int k = 0; k < 3; k++) {
                const int p = (at[i] + k) * PLATE, lo = p > a ? p : a, hi = p + PLATE < b ? p + PLATE : b;
                const int v = hi > lo ? ((hi - lo) * 256 + SCR / 2) / SCR : 0;
                w[i][k] = (uint8_t)(v < left ? v : left);
                left -= w[i][k];
            }
            w[i][0] = (uint8_t)(w[i][0] + left);
        }
    for (int j = 0; j < PLATE; j++)
        for (int i = 0; i < PLATE; i++) {
            uint32_t R = 0, G = 0, B = 0;
            for (int y = 0; y < 3; y++)
                for (int x = 0; x < 3; x++) {
                    const uint32_t k = (uint32_t)w[j][y] * w[i][x];
                    if (k) {
                        const uint32_t c = app_fb[(at[j] + y) * SCR + at[i] + x];
                        R += (c >> 11) * k, G += (c >> 5 & 63) * k, B += (c & 31) * k;
                    }
                }
            *to++ = (uint16_t)((R + 32768) >> 16 << 11 | (G + 32768) >> 16 << 5 | (B + 32768) >> 16);
        }
}
static void draw_pick(void)
{
    static face_t q;
    uint8_t ty[NTYPE];
    const int n = pick_types(ty), t = S->ndood;
    const uint16_t c = DOODAD[ty[pick]].rgb;
    float d = (float)pick - px_;
    px_ = d * d < 0.0001f ? (float)pick : px_ + d * 0.22f;
    int todo = pick;                                       /* one faceplate a frame: one coming into view goes first */
    for (int i = 0; i < n && thumb_of[pick % NTHUMB] == ty[pick] + 1; i++) {
        const float off = ((float)i - px_) * (PLATE + 12);
        if (off > -196.0f && off < 196.0f && thumb_of[i % NTHUMB] != ty[i] + 1)
            todo = i;
    }
    {
        const int i = todo;
        if (i == pick)
            face_of(&q, t, 0);
        else {                                             /* not chosen yet: its first sound, the knobs anywhere */
            char u[8];
            memset(&q, 0, sizeof q);
            q.type = ty[i];
            q.rows = 5;
            q.preset = sound_preset_title(ty[i], 0);
            join(q.count, "1/", ""), number(u, sound_presets(ty[i])), join(q.count + 2, u, "");
            for (int k = 0; k < 4; k++)
                q.has[k] = 1, q.f[k] = q.main[k] = 0.3f + 0.15f * (float)(k * 3 % 4);
        }
        face(&q);
        shrink(thumb[i % NTHUMB]);
        wood = 0;
        thumb_of[i % NTHUMB] = (int8_t)(ty[i] + 1);
    }
    for (int y = 0; y < SCR; y += 4)                       /* the doodad's colour, darker to the bottom */
        rect(0, y, SCR, 4, mix(mix(BACK, c, 0.30f), BACK, (float)y / 260.0f));
    centre(120, 3, "Choose a doodad", WHITE);
    for (int i = 0; i < n; i++) {
        const float off = ((float)i - px_) * (PLATE + 12), far = off < 0.0f ? -off : off;
        const int x0 = 120 - PLATE / 2 + (int)(off + 1000.5f) - 1000, y0 = 19;
        const uint16_t *p = thumb[i % NTHUMB];
        const float dim = far * (0.55f / (PLATE + 12));
        if (x0 >= SCR || x0 + PLATE <= 0 || thumb_of[i % NTHUMB] != ty[i] + 1)
            continue;
        for (int y = 0; y < PLATE; y++)
            for (int x = x0 < 0 ? -x0 : 0; x < PLATE && x0 + x < SCR; x++)
                app_fb[(y0 + y) * SCR + x0 + x] = dim > 0.004f ? mix(p[y * PLATE + x], BACK, dim) : p[y * PLATE + x];
        box(x0 - 1, y0 - 1, PLATE + 2, PLATE + 2, i == pick ? mix(WHITE, BACK, dim) : BACK);
    }
    centre(120, 176, DOODAD[ty[pick]].about[0], WHITE), centre(120, 188, DOODAD[ty[pick]].about[1], WHITE);
    for (int i = 0; i < n; i++)
        rect(120 - n * 5 + i * 10, 204, i == pick ? 8 : 6, 3, i == pick ? WHITE : DIM);
    centre(120, 212, "Play the keys to try it", GREY);
    centre(120, 225, "SEL add   HOME cancel", WHITE);
}
/* the shelf: the highlighted tape shows its face, the others their top edge with the title */
static void draw_songs(void)
{
    static float turn;
    const int n = shelf_count();
    const float d = (float)tape_at - tape_cam;
    char t[24], u[8];
    float y;
    tape_cam = d * d < 0.0001f ? (float)tape_at : tape_cam + d * 0.25f;
    if (pl.on)
        turn += (float)S->tempo * 0.000006f;
    turn -= turn >= 1.0f ? 1.0f : 0.0f;
    if (wood != 1) {                                           /* kept where the chooser keeps its faceplates: only one is in view */
        shelf_back();
        memcpy(thumb, app_fb + 17 * SCR, 173 * SCR * 2);
        memset(thumb_of, 0, sizeof thumb_of);
        wood = 1;
    } else
        memcpy(app_fb + 17 * SCR, thumb, 173 * SCR * 2);
#define SPINE 23.0f
#define FACE 106.0f
    y = 105.0f - FACE * 0.5f - tape_cam * SPINE;           /* all the ones above are shut, but for the one it is on its way from */
    for (int i = 0; i <= n; i++) {
        const float off = (float)i - tape_cam, far = off < 0.0f ? -off : off;
        const float h = far < 1.0f ? FACE + (SPINE - FACE) * far : SPINE;
        if (y + h > 17.0f && y < 190.0f) {
            static cassette_t c;
            memset(&c, 0, sizeof c);
            c.blank = i == n;
            c.hot = i == tape_at;
            if (!c.blank) {
                const int slot = shelf_slot(i);
                const tape_t *p = shelf_tape(slot);
                char *q = c.about;
                shelf_title(slot, c.title);
                c.colour = p->colour;
                c.deck = slot == shelf_cur;
                c.on = c.deck && pl.on;
                c.turn = c.deck ? turn : 0.1f * (float)(i % 5);
                c.ndood = p->ndood;
                for (int k = 0; k < p->ndood; k++)
                    c.dood[k] = DOODAD[p->type[k]].rgb;
                c.full = (float)(p->secs > 360 ? 360 : p->secs) * (1.0f / 360.0f);
                if (p->secs) {
                    number(q, p->secs / 60), q += len(q), *q++ = ':', *q++ = (char)('0' + p->secs % 60 / 10), *q++ = (char)('0' + p->secs % 10);
                    *q = 0, join(q, "  ", ""), q += 2;
                } else
                    join(q, "empty  ", ""), q += 7;
                number(q, p->tempo / 10), q += len(q), join(q, " bpm  ", ""), q += len(q);
                number(q, p->nscene), join(q, q, p->nscene == 1 ? " scene" : " scenes");
            }
            clip(0, 17, SCR, 190);
            cassette(&c, (int)(y + 1000.5f) - 1000, (int)(y + h + 1000.5f) - 1000);
        }
        y += h;
    }
    clip(0, 0, SCR, SCR);
    rect(0, 0, SCR, 17, BACK);
    playing(5, 4);
    text(pl.on ? 18 : 4, 0, "Songs", WHITE, 1);
    if (tape_at < n)
        number(u, tape_at + 1), join(t, u, " of "), number(u, n), join(t, t, u);
    else
        join(t, "New", "");
    text(236 - len(t) * 6, 2, t, GREY, 0);
    rect(0, 190, SCR, 50, BACK);
    if ((int32_t)(msg_until - now_ms) > 0)
        centre(120, 193, msg, WHITE);
    else
        centre(120, 193, tape_at == n ? "SEL starts a new song" : "SEL open  PLAY  SAVE copy  SEQ remove", GREY);
    rect(0, 205, SCR, 35, C(0x1C, 0x1C, 0x1C));
    if (tape_at < n) {
        shelf_title(shelf_slot(tape_at), t);
        char *b = t;
        while (*b && *b != ' ')
            b++;
        *b++ = 0;
        for (char *e = b; *e; e++)
            if (*e == ' ')
                *e = 0;
        cell(0, "word", t, 0, 0, WHITE), cell(1, "word", b, 0, 0, WHITE), cell(2, "colour", "", 0, 0, WHITE);
        rect(135, 222, 30, 8, tape_colour(shelf_tape(shelf_slot(tape_at))->colour));
        cell(3, "at end", shelf_tape(shelf_slot(tape_at))->ends ? "stop" : "loop", 0, 0, WHITE);
    }
}
static void draw_mix(void)
{
    const int n = S->ndood, w = n < 4 ? 60 : SCR / n, x0 = (SCR - n * w) / 2;
    uint32_t key = 2;
    char t[24], u[8];
    for (int i = 0; i < n; i++)
        key = key * 11 + (uint32_t)S->dood[i].type + 1;
    if (wood != key) {
        mixer_back(x0, w, n);
        for (int i = 0; i < n; i++) {
            int k = 0;
            for (const char *q = TI(i).title; q[k] && k < (w - 4) / 6; k++)
                t[k] = q[k];
            t[k] = 0;
            mixer_tape(x0 + i * w, w, t, TI(i).rgb);
        }
        memcpy(thumb, app_fb + 17 * SCR, 173 * SCR * 2);
        memset(thumb_of, 0, sizeof thumb_of);
        wood = key;
    } else
        memcpy(app_fb + 17 * SCR, thumb, 173 * SCR * 2);
    clip(0, 17, SCR, 190);
    for (int i = 0; i < n; i++) {
        const float g = (float)S->dood[i].level * 0.01f, hit = sound_audible(i) ? sound_hit[i] * g : 0.0f;
        const strip_t q = {(float)S->dood[i].level / 127.0f, (float)sound_mix(i, 1) / 127.0f, hit > 1.0f ? 1.0f : hit,
                           S->dood[i].mix >> 7, sound_solo >> i & 1, sound_audible(i), i == V.trk, TI(i).rgb};
        mixer_strip(x0 + i * w, w, &q);
    }
    clip(0, 0, SCR, SCR);
    rect(0, 0, SCR, 17, BACK);
    playing(5, 4);
    text(pl.on ? 18 : 4, 0, "Mixer", WHITE, 1);
    text(236 - len(TI(V.trk).title) * 6, 2, TI(V.trk).title, TI(V.trk).rgb, 0);
    rect(0, 190, SCR, 50, BACK);
    if ((int32_t)(msg_until - now_ms) > 0)
        centre(120, 193, msg, WHITE);
    else
        centre(120, 193, "SEL mute    SEQ solo    EDIT song", GREY);
    rect(0, 205, SCR, 35, C(0x1C, 0x1C, 0x1C));
    static const char *const MT[4] = {"level", "pan", "echo", "reverb"};
    for (int k = 0; k < 4; k++) {
        const int v = sound_mix(V.trk, k);
        if (k == 1 && v == 64)
            join(t, "middle", "");
        else if (k == 1)
            number(u, v < 64 ? 64 - v : v - 64), join(t, v < 64 ? "L " : "R ", u);
        else
            number(t, v);
        cell(k, MT[k], t, k == 1 ? 0 : v, 127, TI(V.trk).rgb);
        if (k == 1) {                                      /* from the middle out */
            const int x = 90 + (v - 64) * 22 / 64;
            rect(68, 234, 44, 3, DIM), rect(x < 90 ? x : 90, 234, x < 90 ? 90 - x : x - 90, 3, TI(V.trk).rgb), rect(90, 233, 1, 5, WHITE);
        }
    }
}
void app_frame(uint32_t ms)
{
    now_ms += ms;
    for (int t = 0; t < MAXD; t++)
        sound_hit[t] = sound_hit[t] > 0.02f ? sound_hit[t] * (1.0f - (float)(ms > 60 ? 60 : ms) * 0.0065f) : 0.0f;
    if (nt.on && nt_at() < 0)
        nt.on = 0;
    if (pl.moved != seen_moved) {                          /* the song went on to another scene: follow it */
        seen_moved = pl.moved;
        if (pl.on && !ghost && !carry.on && (V.scene != pl.scene))
            look(V.trk, pl.scene);
    }
    if (pl.edits != seen_edits) {
        seen_edits = pl.edits;
        changes++;
    }
    if (pl.full) {
        pl.full = 0;
        say("The song is full", "");
    }
    if (changes != seen_changes) {                         /* a second after the last change, the song goes to its place */
        seen_changes = changes;
        quiet_ms = 0;
    } else if (changes != kept && (quiet_ms += ms) > 1000)
        keep();
    clip(0, 0, SCR, SCR);
    if (V.page == PG_PANEL || V.page == PG_PICK || V.page == PG_SONGS || V.page == PG_MIX) {
        V.page == PG_PANEL ? draw_panel() : V.page == PG_MIX ? draw_mix() : V.page == PG_PICK ? draw_pick() : draw_songs();
        return;
    }
    rect(0, 0, SCR, SCR, BACK);
    draw_head();
    if (V.page == PG_MAP)
        draw_map();
    else
        draw_clip();
    if ((int32_t)(msg_until - now_ms) > 0)
        centre(120, 193, msg, WHITE);
    else if (pl.on && pl.next >= 0) {                      /* still playing, and recording, the scene before */
        char t[56], a[16], b[16];
        song_scene_title(S, pl.scene, a);
        song_scene_title(S, pl.next, b);
        join(t, pl.rec ? "Recording " : "Playing ", a);
        join(t + len(t), ", next ", b);
        centre(120, 193, t, pl.rec ? RED : WHITE);
    } else if (carry.on)
        centre(120, 193, "SAVE puts a copy here  SEQ cancels", WHITE);
    else if (V.page == PG_MAP && ghost)
        centre(120, 193, "Turn back up to cancel", GREY);
    else if (V.page == PG_MAP) {
        int n;
        song_clip(S, V.scene, V.trk, &n);
        centre(120, 193, n || S->nscene < 2 ? "Copy: SAVE clip SEL scene   SEQ clear" : "SEL copy scene    SEQ remove scene", GREY);
    }
    else if (V.page == PG_WRITE && !ghost) {
        int n;
        song_clip(S, V.scene, V.trk, &n);
        centre(120, 193, !n ? "SEL writes a part" : write_own(S, V.scene, V.trk) ? "SEL new version    ARP the last one" : "SEL writes over your notes", GREY);
    } else if (V.page == PG_CHORDS && !ghost) {              /* the scene's first four chords */
        char t[40];
        uint8_t deg[MAXBARS];
        t[0] = 0;
        write_chords(S, V.scene, deg);
        for (int b = 0; b < 4; b++) {
            char u[8];
            write_chord_text(S, deg[b], u);
            join(t + len(t), b ? "   " : "", u);
        }
        centre(120, 193, t, WHITE);
    } else if (V.page == PG_EDIT)
        centre(120, 193, "SEQ clear clip    ARP undo", GREY);
    else if (!sound_audible(V.trk))
        centre(120, 193, S->dood[V.trk].mix & 128 ? "Muted in the mixer" : "Another doodad is soloed", GREY);
    else if (nt_at() >= 0)
        centre(120, 193, "Knobs change it   SEQ removes it", GREY);
    else
        for (int t = 0; t < S->ndood; t++)
            rect(120 - S->ndood * 11 / 2 + t * 11, 198, t == V.trk ? 8 : 6, 3, t == V.trk ? TI(t).rgb : C(0x44, 0x44, 0x44));
    draw_strip();
}
