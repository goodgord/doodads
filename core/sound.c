/* SPDX-License-Identifier: GPL-3.0-only */
/* The mix follows LOOM-8's app/engine.c (render_sub, engine_render; Charles Vestal, MPL-2.0): kits, voices, the two
 * sends (FX 1's return feeds nothing here), then the master. So do the sharing between two cores (ws_take1, core2_job) and
 * what is left out when there is too much to do (engine_load). kit_load follows its app/ui.c kit_factory. */
#include "sound.h"
#include "write.h"
#include "synth.h"
#include "drumline.h"
#include "fx.h"
#include "efx.h"
#include "fastmath.h"
#include "kits.h"
#include <string.h>

#define RGB(r, g, b) (uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3)
const doodad_t DOODAD[NTYPE] = {
    {"Thumper", {"Drums. Eleven sounds", "on the white keys"}, RGB(0xED, 0x93, 0xB1)},
    {"Squelcher", {"Rubbery acid bass", "One note at a time"}, RGB(0x5D, 0xCA, 0xA5)},
    {"Tinkler", {"Bells and electric", "pianos"}, RGB(0xFA, 0xC7, 0x75)},
    {"Stacker", {"Big stacked synths", "Basses, leads and pads"}, RGB(0x85, 0xB7, 0xEB)},
    {"Sweeper", {"Sounds that change", "shape as they play"}, RGB(0xF2, 0x8E, 0x5C)},
    {"Swirler", {"An organ with a", "spinning speaker"}, RGB(0xC9, 0x8C, 0xE3)},
    {"Twanger", {"Plucked, bowed and", "blown things"}, RGB(0xD8, 0xA8, 0x6A)},
    {"Clanger", {"Metal, glass and wood", "to hit or bow"}, RGB(0x9A, 0xC9, 0xD2)},
    {"Crooner", {"Oohs, aahs and", "whispers"}, RGB(0xAF, 0xA9, 0xEC)},
    {"Fistful", {"A whole chord from", "every key"}, RGB(0xF0, 0x7C, 0x74)},
};
static const uint8_t ENGINE[NTYPE] = {EG_DRUMLINE, EG_ACID, EG_RAYON, EG_KNIT, EG_JACQUARD, EG_BELLOWS, EG_CANE, EG_LACE,
                                      EG_VOILE, EG_TARTAN};
/* the pages of knobs: a parameter of synth.h, or one of these */
enum { K_NONE = -1, K_TUNE = -2, K_DRUM = -20 };           /* K_DRUM + 0..7: the chosen drum's (DRUM_AT) */
typedef struct { const char *title; int16_t k[4]; } page_t;
static const page_t KIT_PG[NPAGE] = {
    {"kit", {K_TUNE, TP_R, TP_RES, TP_KTRK}}, {"drum", {K_DRUM, K_DRUM + 1, K_DRUM + 2, K_DRUM + 3}},
    {"drum mix", {K_DRUM + 4, K_DRUM + 5, K_DRUM + 6, K_DRUM + 7}}, {"finish", {TP_CUT, TP_FENV, TP_S, TP_LEVEL}}};
static const page_t ACID_PG[NPAGE] = {
    {"main", {TP_CUT, TP_RES, TP_FENV, TP_X1}}, {"tone", {TP_E1, TP_E2, TP_E3, TP_E4}},
    {"envelope", {TP_D, TP_S, TP_R, TP_A}}, {"grit", {TP_X2, TP_X3, TP_KTRK, K_NONE}}, {"space", {TP_SEND1, TP_SEND2, K_NONE, TP_LEVEL}}};
static const page_t SYNTH_PG[NPAGE] = {
    {"main", {TP_E1, TP_E2, TP_E3, TP_E4}}, {"more", {TP_X1, TP_X2, TP_X3, TP_X4}},
    {"filter", {TP_CUT, TP_RES, TP_FENV, TP_FTYPE}}, {"envelope", {TP_A, TP_D, TP_S, TP_R}},
    {"wobble", {TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LX}}, {"space", {TP_SEND1, TP_SEND2, TP_PORTA, TP_LEVEL}}};
static const uint8_t DRUM_AT[8] = {DP_K1, DP_K2, DP_K3, DP_K4, DP_VOLUME, DP_PAN, DP_SEND1, DP_SEND2};
static const char *const DRUM_NM[4] = {"volume", "pan", "echo", "reverb"};
#define TUNE0 64
#define NKIT 2                                             /* kits, and acid basses, in a song at most */

static song_t *S;
static uint8_t par[NTRK + 1][NTP];
static uint64_t sy_mem[(SYNTH_BYTES + 7) / 8], dl_mem[NKIT][(DRUMLINE_BYTES + 7) / 8], fx_mem[2][(FXSLOT_BYTES + 7) / 8],
    ms_mem[(MASTER_BYTES + 7) / 8];
#define SY ((synth_t *)sy_mem)
#define DL(u) ((drumline_t *)dl_mem[u])
#define FX(k) ((fxslot_t *)fx_mem[k])
#define MS ((master_t *)ms_mem)
static int8_t unit[MAXD];                                  /* the kit each doodad plays, -1 none */
static float gl_cur[NKIT], pan_cur[NKIT], songpos, click_ph, click_a, click_hz;
uint32_t sound_faults;
float sound_hit[MAXD];
uint8_t sound_last[MAXD], sound_drum_sel, sound_solo, sound_voices = NVOICE;
#define MOST 128u                                          /* frames in a render at most */
static float sent[2][MOST];                                /* what the last block sent to the effects */
static uint32_t sent_n, slow_q8, late_pct, calm, lite_calm;
static uint8_t lite, lite_now, voices_now = NVOICE;

static int kit_uses_missing(const uint8_t *p)              /* the 909 cymbals need samples this build does not carry */
{
    for (int k = 0; k < DL_NSOUND; k++)
        if (p[TP_DRUM(k, DP_MODEL)] >= DM_909CH && p[TP_DRUM(k, DP_MODEL)] <= DM_909CRASH)
            return 1;
    return 0;
}
static void kit_load(uint8_t *p, int k)
{
    uint32_t pos = 0;
    sound_default(p, EG_DRUMLINE);
    for (int i = 0; i < k; i++)
        for (int key = 0; key < DL_NSOUND; key++) {
            const uint8_t model = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_M_TAB);
            const uint8_t hdr = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_H_TAB), nk = hdr & 15u;
            p[TP_DRUM(key, DP_MODEL)] = model;
            for (int j = 0; j < 8; j++) {
                uint8_t v = j < nk ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 0u;
                p[j < 4 ? TP_DRUM(key, DP_K1 + j) : TP_DRUMX(key, j - 4)] = v;
            }
            p[TP_DRUM(key, DP_VOLUME)] = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB);
            p[TP_DRUM(key, DP_PAN)] = hdr & 16u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 64u;
            p[TP_DRUM(key, DP_MODE)] = hdr & 32u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 0u;
            p[TP_DRUM(key, DP_DECAY)] = hdr & 64u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 127u;
        }
}
static uint8_t kits[NGKITS + 1], nkits;
static void kits_find(void)
{
    static uint8_t p[NTP];
    nkits = 0;
    for (int k = 0; k <= NGKITS; k++) {
        kit_load(p, k);
        if (!kit_uses_missing(p))
            kits[nkits++] = (uint8_t)k;
    }
}
int sound_presets(int type)
{
    int n = 0;
    if (type == D_THUMPER)
        return nkits;
    for (int k = 0; k < NPRESETS; k++)
        n += preset_eng(k) == ENGINE[type];
    return n;
}
const char *sound_preset_title(int type, int k)
{
    if (type == D_THUMPER)
        return k < nkits && kits[k] ? nm_at(GKIT_NAME, kits[k] - 1) : "Loom";
    return preset_nm(preset_first(ENGINE[type]) + k);
}
const char *sound_drum_title(int d) { return nm_at(DL_SOUND_NAME, d); }
int sound_room(int type)
{
    int n = 0;
    if (type != D_THUMPER && type != D_SQUELCHER)
        return 1;
    for (int t = 0; t < S->ndood; t++)
        n += S->dood[t].type == type;
    return n < NKIT;
}

static void kit_filter(int t)
{
    if (unit[t] >= 0)
        drumline_filter(DL(unit[t]), FT_DYNAMIC, par[t][TP_CUT], par[t][TP_RES], par[t][TP_FENV], par[t][TP_KTRK]);
}
static const page_t *pages(int t)
{
    int ty = S->dood[t].type;
    return ty == D_THUMPER ? KIT_PG : ty == D_SQUELCHER ? ACID_PG : SYNTH_PG;
}
static int at_drum(int id) { return id >= K_DRUM && id < K_DRUM + 8 ? id - K_DRUM : -1; }
static uint8_t *drum_par(int t, int d, int i) { return &par[t][TP_DRUM(d, DRUM_AT[i])]; }
int sound_has(int t, int pg, int k)
{
    int id = pages(t)[pg].title ? pages(t)[pg].k[k] : K_NONE;
    if (id == K_NONE)
        return 0;
    if (id < 0)
        return 1;
    const tp_info_t *i = tp_info_par(id, par[t]);
    return i->hi > i->lo && !NM_IS_NONE(i->name);
}
const char *sound_page(int t, int pg)
{
    for (int k = 0; k < 4; k++)
        if (sound_has(t, pg, k) || (S->dood[t].type >= D_TINKLER && pg == 4))   /* (the wobble is all blank while off) */
            return pages(t)[pg].title;
    return 0;
}
static void range(int t, int id, int *lo, int *hi)
{
    *lo = 0;
    *hi = 127;
    if (id == K_TUNE)
        *lo = TUNE0 - 12, *hi = TUNE0 + 12;
    else if (id >= 0) {
        const tp_info_t *i = tp_info_par(id, par[t]);
        *lo = i->lo;
        *hi = i->hi;
    }
}
static int value(int t, int id)
{
    int d = at_drum(id);
    if (id == K_TUNE)
        return S->dood[t].knob[0] == 255 ? TUNE0 : S->dood[t].knob[0];
    if (id == TP_LEVEL)                                    /* (par has 0 while it is muted) */
        return S->dood[t].level;
    return d >= 0 ? *drum_par(t, sound_drum_sel, d) : par[t][id];
}
void sound_drop(int t)
{
    synth_all_off(SY, t);
    if (unit[t] >= 0)
        drumline_choke(DL(unit[t]));
    unit[t] = -1;
}
void sound_load(int t)
{
    dood_t *d = &S->dood[t];
    const page_t *pg = pages(t);
    if (d->preset >= sound_presets(d->type))
        d->preset = 0;
    synth_all_off(SY, t);
    if (d->type == D_THUMPER) {
        kit_load(par[t], kits[d->preset]);
        par[t][TP_FTYPE] = FT_DYNAMIC;
        par[t][TP_CUT] = par[t][TP_RES] = par[t][TP_FENV] = 0;
        par[t][TP_KTRK] = 127;
        for (int s = 0; s < NDRUM_; s++)
            for (int i = 0; i < 8; i++)
                if (d->drum[s][i] < 128)
                    *drum_par(t, s, i) = d->drum[s][i];
        if (d->knob[0] != 255 && (d->knob[0] < TUNE0 - 12 || d->knob[0] > TUNE0 + 12))
            d->knob[0] = 255;
    } else {
        sound_default(par[t], ENGINE[d->type]);
        preset_sound(par[t], preset_first(ENGINE[d->type]) + d->preset);
        synth_sound_new(t);
    }
    for (int p = 0; p < NPAGE; p++)
        for (int k = 0; k < 4; k++) {
            int v = d->knob[p * 4 + k], lo, hi;
            if (!pg[p].title || pg[p].k[k] < 0 || pg[p].k[k] == TP_LEVEL || v == 255)
                continue;
            range(t, pg[p].k[k], &lo, &hi);
            par[t][pg[p].k[k]] = (uint8_t)(v < lo ? lo : v > hi ? hi : v);
        }
    sound_level(t);
    if (d->type != D_THUMPER) {
        if (unit[t] >= 0)
            sound_drop(t);
        return;
    }
    if (unit[t] < 0)
        for (int u = 0; u < NKIT && unit[t] < 0; u++) {
            int used = 0;
            for (int o = 0; o < MAXD; o++)
                used |= unit[o] == u;
            if (!used)
                unit[t] = (int8_t)u;
        }
    if (unit[t] >= 0) {
        drumline_init(DL(unit[t]), par[t]);
        drumline_cs(DL(unit[t]), unit[t]);
        gl_cur[unit[t]] = -1.0f;
        kit_filter(t);
    }
}
int sound_audible(int t)
{
    const int all = (1 << S->ndood) - 1;
    return t >= S->ndood || (!(S->dood[t].mix & 128) && (!(sound_solo & all) || sound_solo >> t & 1));     /* (the chooser's: always) */
}
void sound_level(int t)
{
    par[t][TP_LEVEL] = sound_audible(t) ? S->dood[t].level : 0;
    par[t][TP_PAN] = (uint8_t)(64 + dood_pan(&S->dood[t]));
}
/* a kit's own echo and reverb, on top of each drum's: where the other doodads keep their fifth page */
#define KIT_SEND(t, k) S->dood[t].knob[16 + (k)]
static int send_at(int t, int id)                          /* its place among the knobs */
{
    for (int i = 0; i < NPAGE * 4; i++)
        if (pages(t)[i / 4].title && pages(t)[i / 4].k[i % 4] == id)
            return i;
    return -1;
}
int sound_mix(int t, int k)
{
    if (k < 2)
        return k ? 64 + dood_pan(&S->dood[t]) : S->dood[t].level;
    if (S->dood[t].type == D_THUMPER)
        return KIT_SEND(t, k - 2) < 128 ? KIT_SEND(t, k - 2) : 0;
    return par[t][k == 2 ? TP_SEND1 : TP_SEND2];
}
void sound_mix_turn(int t, int k, int by)
{
    const int was = sound_mix(t, k), id = k == 2 ? TP_SEND1 : TP_SEND2;
    int v = was + by * 3;
    if (k == 1 && (was - 64) * (v - 64) < 0)               /* it stops in the middle on the way past */
        v = 64;
    if (k == 0 && (was - 100) * (v - 100) < 0)             /* and at the level a doodad starts with */
        v = 100;
    v = v < 0 ? 0 : v > 127 ? 127 : v;
    if (k == 0)
        S->dood[t].level = (uint8_t)v;
    else if (k == 1)
        S->dood[t].mix = (uint8_t)((S->dood[t].mix & 128) | ((v - 64) & 127));
    else if (S->dood[t].type == D_THUMPER)
        KIT_SEND(t, k - 2) = (uint8_t)v;
    else if (send_at(t, id) >= 0)
        S->dood[t].knob[send_at(t, id)] = par[t][id] = (uint8_t)v;
    sound_level(t);
}
int sound_knob(int t, int pg, int k, int *hi)
{
    int id = pages(t)[pg].k[k], lo;
    *hi = 0;
    if (!sound_has(t, pg, k))
        return 0;
    range(t, id, &lo, hi);
    *hi -= lo;
    return value(t, id) - lo;
}
void sound_turn(int t, int pg, int k, int by)
{
    int id = pages(t)[pg].k[k], lo, hi, v, dr = at_drum(id);
    if (!sound_has(t, pg, k))
        return;
    range(t, id, &lo, &hi);
    v = value(t, id) + by * (hi - lo > 32 ? 3 : 1);
    v = v < lo ? lo : v > hi ? hi : v;
    if (dr >= 0) {
        S->dood[t].drum[sound_drum_sel][dr] = *drum_par(t, sound_drum_sel, dr) = (uint8_t)v;
        return;
    }
    if (id == TP_LEVEL)
        S->dood[t].level = (uint8_t)v;
    else
        S->dood[t].knob[pg * 4 + k] = (uint8_t)v;
    if (id >= 0)
        par[t][id] = (uint8_t)v;
    sound_level(t);
    kit_filter(t);
}
void sound_knob_title(int t, int pg, int k, char out[20])
{
    int id = pages(t)[pg].k[k], d = at_drum(id), n = 0;
    const char *s = "";
    if (sound_has(t, pg, k))
        s = id == K_TUNE ? "tune" : d >= 4 ? DRUM_NM[d - 4]
          : d >= 0 ? nm_at(DM_KNOB, par[t][TP_DRUM(sound_drum_sel, DP_MODEL)] * 4 + d)
          : id == TP_SEND1 ? "echo" : id == TP_SEND2 ? "reverb" : id == TP_LEVEL ? "level"
          : id == TP_R && S->dood[t].type == D_THUMPER ? "decay" : id == TP_RES && S->dood[t].type == D_THUMPER ? "punch"
          : id == TP_KTRK && S->dood[t].type == D_THUMPER ? "tone" : TXT(tp_info_par(id, par[t])->name);
    for (; s[n] && n < 9; n++)
        out[n] = s[n] == '_' ? ' ' : s[n];
    out[n] = 0;
}
void sound_knob_text(int t, int pg, int k, char out[20])
{
    int id = pages(t)[pg].k[k], v;
    char u[8] = "", *p = out;
    out[0] = 0;
    if (!sound_has(t, pg, k))
        return;
    v = value(t, id);
    if (id >= 0)
        tp_text_par(id, v, par[t], out, u);
    else {
        if (id == K_TUNE || id == K_DRUM + 5) {            /* about the middle */
            v -= 64;
            *p++ = v < 0 ? '-' : '+';
            v = v < 0 ? -v : v;
        }
        if (v >= 100)
            *p++ = '1';
        if (v >= 10)
            *p++ = (char)('0' + v / 10 % 10);
        *p++ = (char)('0' + v % 10);
        *p = 0;
    }
    size_t n = strlen(out);
    for (int i = 0; u[i] && n < 18; i++)
        out[n++] = u[i];
    out[n] = 0;
}

static void fx_setup(void)
{
    /* LOOM-8's own two sends (app/project.c): a delay, and a lush reverb with its low end cut */
    const uint8_t dk[3] = {EFX[EF_DELAY].def[0], EFX[EF_DELAY].def[1], EFX[EF_DELAY].def[2]};
    static const uint8_t rk[3] = {64, 64, 56}, rx[4] = {RV_LUSH_S, 48, 0, 0};
    int need, at = 0;
    fx_init(FX(0));
    fx_init(FX(1));
    fx_set(FX(0), EF_DELAY, dk, EFX[EF_DELAY].xdef);
    fx_filter(FX(0), 40, 127);
    fx_set(FX(1), EF_REVERB, rk, rx);
    fx_filter(FX(1), 52, 127);
    memset(&efx_send_used, 0, sizeof efx_send_used);
    for (int k = 0; k < 2; k++) {                         /* their memory, at the start of the pool and never moved */
        need = fx_need(FX(k));
        efx_mark(&efx_send_used, at, need);
        while (fx_memory(FX(k), efx_pool[at], need))
            ;
        at += need;
    }
}
void sound_init(song_t *s)
{
    S = s;
    for (int t = 0; t <= NTRK; t++)
        sound_default(par[t], EG_KNIT);
    kits_find();
    synth_init(SY, par);
    synth_kpar = (const uint8_t(*)[NTP])par;
    memset(unit, -1, sizeof unit);
    memset(sound_hit, 0, sizeof sound_hit);
    sound_drum_sel = sound_solo = 0;
    fx_setup();
    master_init(MS);
    memset(sent, 0, sizeof sent);
    sent_n = 0;
    sound_voices = voices_now = NVOICE, lite = lite_now = 0;
    slow_q8 = late_pct = calm = lite_calm = 0;
    synth_acid_lite(SY, 0);
    for (int t = 0; t < S->ndood; t++)
        sound_load(t);
    click_a = 0.0f;
}
void sound_on(int t, int pitch, int vel, uint32_t tag)
{
    synth_note_on(SY, t, pitch, vel, 0, tag);
    master_key(MS, PB_T1 + t, vel, 0);
    sound_hit[t] = (float)vel * (1.0f / 100.0f);
    sound_last[t] = (uint8_t)pitch;
}
void sound_off(int t, uint32_t tag) { synth_note_off(SY, t, tag); }
void sound_drum(int t, int d, int vel)
{
    if (unit[t] < 0)
        return;
    drumline_hit(DL(unit[t]), d, vel, value(t, K_TUNE) - TUNE0, 0, 0);
    sound_hit[t] = (float)vel * (1.0f / 100.0f);
    sound_last[t] = (uint8_t)d;
    synth_duck_trigger(SY, t);
    if (d == 0 || par[t][TP_DRUM(d, DP_MODEL)] == DM_KICK) {
        master_key(MS, PB_KICK, vel, 1);
        synth_duck_trigger(SY, DUCK_KICK);
    }
}
void sound_click(int strong)
{
    click_a = 0.25f;
    click_ph = 0.0f;
    click_hz = strong ? 1760.0f : 1175.0f;
}
void sound_silence(void)
{
    synth_choke_all(SY);
    for (int t = 0; t < MAXD; t++)
        if (unit[t] >= 0)
            drumline_choke(DL(unit[t]));
}
float sound_sin(float x)
{
    x -= (float)(int32_t)x;
    return efx_sin(x < 0.0f ? x + 1.0f : x);
}
/* ---- too much to do: the acid basses get simpler first, then fewer voices sound, and come back two at a time ---- */
void sound_busy(uint32_t pct, uint32_t frames)
{
    synth_load_hint(SY, pct, 0);
    if (pct > 95u)
        lite = 1, lite_calm = 0;
    else if (pct >= 85u)
        lite_calm = 0;
    else if (lite && (lite_calm += frames) >= 44100u)
        lite = 0;
    slow_q8 = (slow_q8 * 63u + pct * 256u) / 64u;
    late_pct = late_pct + pct > 100u ? late_pct + pct - 100u : 0u;     /* how far behind it is, in blocks of the sound */
    if (late_pct >= 40u || slow_q8 > 90u * 256u)
        sound_voices = NVOICE / 2, calm = 0;
    else if (slow_q8 >= 80u * 256u)
        calm = 0;
    else if (sound_voices < NVOICE && (calm += frames) >= 44100u)
        sound_voices += 2, calm = 0;
    if (late_pct > 100u)
        late_pct = 0;
}
static void busy_apply(void)
{
    if (lite != lite_now)
        synth_acid_lite(SY, lite_now = lite);
    if (sound_voices != voices_now)
        synth_limit(SY, voices_now = sound_voices);
}

/* ---- two cores ---- */
static cores_t two;
static uint8_t have_two;
void sound_cores(const cores_t *c)
{
    have_two = c != 0;
    if (c)
        two = *c, synth_clock = c->clock;
}
static void sync(void)
{
    if (have_two)
        two.sync();
}
/* the effects run a block behind: on the sends of the last block, while this one's voices play. They take the wait back
 * out of the echo's time; the reverb begins that much later (3 ms) */
static float back[2][2][MOST], c2_l[MOST], c2_r[MOST], c2_s1[MOST], c2_s2[MOST];
/* the voices to play, the dearest at the end. The second core takes them from the start and the first from the end, until
 * they meet. Each writes its own count, then reads the other's: two that took the same one both give it back */
static int8_t queue[NVOICE];
static int32_t queue_n;
static volatile int32_t took2, took1;
static int take2(void)
{
    const int32_t a = took2 + 1;
    int v;
    took2 = a;
    sync();
    if (a > queue_n || a + took1 > queue_n) {
        took2 = a - 1;
        sync();
        return -1;
    }
    v = queue[a - 1];
    return v >= 0 && v < NVOICE ? v : -1;
}
static int take1(void)
{
    const int32_t b = took1 + 1;
    took1 = b;
    sync();
    if (took2 + b > queue_n) {
        took1 = b - 1;
        sync();
        return -1;
    }
    return queue[queue_n - b];
}
static void effects(void)
{
    memset(back, 0, sizeof back);
    for (int k = 0; k < 2 && sent_n; k++)
        fx_process_lag(FX(k), sent[k], back[k][0], back[k][1], sent_n, (int)sent_n);
}
static void clear2(uint32_t n)
{
    const uint32_t z = n * sizeof(float);
    memset(c2_l, 0, z), memset(c2_r, 0, z), memset(c2_s1, 0, z), memset(c2_s2, 0, z);
}
static void job2(uint32_t n)                               /* the second core's: the effects, then what voices it can */
{
    int v;
    n = n > MOST ? MOST : n;
    effects();
    clear2(n);
    while ((v = take2()) >= 0)
        synth_render_on(SY, 1, v, v + 1, c2_l, c2_r, c2_s1, c2_s2, n);
}
void sound_render(float *ol, float *or, uint32_t n)
{
    static float pl_[128], pr_[128], ml[128], mr[128], s1[128], s2[128], dl[128], dr[128], d1[128], d2[128];
    const float bpm = (float)S->tempo * 0.1f;
    const uint32_t z = n * sizeof(float);
    float chk = 0.0f;
    int on2;
    memset(pl_, 0, z), memset(pr_, 0, z), memset(ml, 0, z), memset(mr, 0, z), memset(s1, 0, z), memset(s2, 0, z);
    synth_tempo(SY, bpm);
    fx_tempo(FX(0), bpm);
    fx_tempo(FX(1), bpm);
    master_tempo(MS, bpm);
    master_filters_block(MS, n);
    songpos += (float)n * bpm * (4.0f / (60.0f * 44100.0f));
    if (songpos >= (float)EFX_SONG)
        songpos -= (float)EFX_SONG;
    efx_song = songpos;
    synth_conductor(S->key ? (S->key - 1) / 2 : 0, write_scale(S->key), 0);
    busy_apply();
    synth_prepare(SY, n);
    queue_n = synth_order(SY, queue);
    synth_idle(SY, queue, (int)queue_n, n);
    took1 = took2 = 0;
    sync();
    on2 = have_two && two.run(job2, n);
    if (!on2)
        effects();
    for (int t = 0; t < MAXD; t++) {
        const int u = unit[t];
        const float g = tp_level_gain(par[t][TP_LEVEL]);
        const float pan = (float)dood_pan(&S->dood[t]) * (1.0f / 63.0f);
        const float e1 = (float)sound_mix(t, 2) * (0.5f / 127.0f), e2 = (float)sound_mix(t, 3) * (0.5f / 127.0f);
        float c, p;
        if (u < 0 || !synth_slots_ring(SY, t, drumline_sounding(DL(u)), n))
            continue;
        c = gl_cur[u] < 0.0f ? g : gl_cur[u];
        p = gl_cur[u] < 0.0f ? pan : pan_cur[u];
        memset(dl, 0, z), memset(dr, 0, z), memset(d1, 0, z), memset(d2, 0, z);
        drumline_render(DL(u), dl, dr, d1, d2, n);
        synth_kit_slots(SY, t, dl, dr, 0, n);
        for (uint32_t i = 0; i < n; i++) {
            c += (g - c) * 0.0022651f;
            p += (pan - p) * 0.0022651f;
            pl_[i] += dl[i] * c * (p > 0.0f ? 1.0f - fm_minf(p, 1.0f) : 1.0f);
            pr_[i] += dr[i] * c * (p < 0.0f ? 1.0f + fm_maxf(p, -1.0f) : 1.0f);
            s1[i] += (d1[i] + (dl[i] + dr[i]) * e1) * c;
            s2[i] += (d2[i] + (dl[i] + dr[i]) * e2) * c;
        }
        gl_cur[u] = c;
        pan_cur[u] = p;
    }
    for (int v; (v = take1()) >= 0;)
        synth_render_on(SY, 0, v, v + 1, ml, mr, s1, s2, n);
    if (on2) {
        if (two.wait()) {                                  /* the second core failed: its share is done again here */
            effects();
            synth_bus_reset(SY, 1);
            clear2(n);
            for (int i = 0; i < took2 && i < queue_n; i++)
                synth_render_on(SY, 0, queue[i], queue[i] + 1, c2_l, c2_r, c2_s1, c2_s2, n);
        }
        sync();
        for (int i = took2; i < queue_n - took1; i++)      /* one that both gave back */
            synth_render_on(SY, 0, queue[i], queue[i] + 1, ml, mr, s1, s2, n);
        for (uint32_t i = 0; i < n; i++)
            ml[i] += c2_l[i], mr[i] += c2_r[i], s1[i] += c2_s1[i], s2[i] += c2_s2[i];
    }
    for (uint32_t i = 0; i < n; i++) {
        ml[i] += back[0][0][i] + back[1][0][i], mr[i] += back[0][1][i] + back[1][1][i];
        sent[0][i] = s1[i], sent[1][i] = s2[i];
    }
    sent_n = n;
    master_process(MS, pl_, pr_, ml, mr, ol, or, n);
    for (uint32_t i = 0; i < n; i++) {
        if (click_a > 0.0005f) {
            float c = efx_sin(click_ph) * click_a;
            click_ph += click_hz * (1.0f / 44100.0f);
            click_ph -= click_ph >= 1.0f ? 1.0f : 0.0f;
            click_a *= 0.9985f;
            ol[i] += c;
            or[i] += c;
        }
        chk += ol[i] + or[i];
    }
    if (!(chk - chk == 0.0f)) {                            /* not a number: this block silent, every state cleared */
        memset(ol, 0, z), memset(or, 0, z);
        synth_cut(SY);
        for (int t = 0; t < MAXD; t++)
            if (unit[t] >= 0) {
                drumline_init(DL(unit[t]), par[t]);
                kit_filter(t);
            }
        fx_clear(FX(0));
        fx_clear(FX(1));
        memset(sent, 0, sizeof sent);
        master_clear(MS);
        sound_faults++;
    }
}
