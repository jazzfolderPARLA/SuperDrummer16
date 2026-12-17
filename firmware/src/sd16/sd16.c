/* SPDX-License-Identifier: GPL-3.0-only */
/* Super Summer 16: motor de muestras (12 voces) y reproductor de patrones. Ver sd16.h. */
#include <stddef.h>
#include "sd16.h"
#include "sd16_kit_data.h"

#define ENV_DEC 512                  /* corte de choke / all-off: ~64 muestras */

typedef struct {
    const int16_t *p;
    uint32_t len, idx, step, age;
    uint16_t frac;
    int32_t gl, gr, env;
    uint8_t on, rel, choke, snd;
} sd_voice_t;

static sd_voice_t V[SD_NVOICE];
static uint32_t age_ctr;
static uint8_t  note_snd[128];       /* nota -> sonido (0xFF = sin sonido) */
static int8_t   note_st[128];        /* nota -> semitonos de desviacion (toms, alias) */
static int16_t  tune_c[SD_NSND];
static uint8_t  lvl[SD_NSND];
static int8_t   pan_[SD_NSND];
#define MASTER 24000                 /* Q15: margen para sumar varias voces */

static const uint32_t POW2_12[13] = {   /* 2^(i/12) en Q16 */
    65536, 69433, 73561, 77936, 82570, 87480, 92682, 98193, 104032, 110218, 116772, 123715, 131072 };

static uint32_t mulq16(uint32_t a, uint32_t b)       /* (a*b)>>16 sin 64 bits; el resultado debe caber en 32 */
{
    uint32_t ah = a >> 16, al = a & 0xFFFFu, bh = b >> 16, bl = b & 0xFFFFu;
    return ((ah * bh) << 16) + ah * bl + al * bh + ((al * bl) >> 16);
}

static uint32_t pow2_cents(int32_t c)                /* 2^(c/1200) en Q16, c en -2400..+2400 */
{
    int32_t o = c >= 0 ? c / 1200 : -((-c + 1199) / 1200);
    int32_t r = c - o * 1200, s = r / 100, f = r % 100;
    uint32_t t = POW2_12[s] + ((POW2_12[s + 1] - POW2_12[s]) * (uint32_t)f) / 100u;
    return o >= 0 ? t << o : t >> -o;
}

static void alias(uint8_t from, uint8_t to, int8_t semis)
{
    if (note_snd[from] == 0xFF && note_snd[to] != 0xFF) { note_snd[from] = note_snd[to]; note_st[from] = semis; }
}

void sd_init(void)
{
    uint32_t i;
    sd_zero(V, sizeof V);
    { uint32_t k; for (k = 0; k < 128; k++) note_snd[k] = 0xFF; };
    sd_zero(note_st, sizeof note_st);
    for (i = 0; i < SD_NSND; i++) {
        note_snd[SD_SND[i].note & 127] = (uint8_t)i;
        tune_c[i] = 0; lvl[i] = SD_SND[i].level; pan_[i] = SD_SND[i].pan;
    }
    alias(35, 36, 0);  alias(41, 43, -3); alias(45, 47, -2); alias(48, 47, 2);
    alias(52, 49, 0);  alias(55, 57, 0);  alias(59, 51, 0);  alias(54, 56, 0);
    age_ctr = 0;
}

static uint32_t velq15(uint32_t vel) { return (vel * vel * 32767u) / (127u * 127u); }

int sd_note_on(uint8_t note, uint8_t vel)
{
    uint32_t i, s, best = 0, bage = 0xFFFFFFFFu;
    int slot = -1;
    const sd_snd_t *d;
    sd_voice_t *v;
    int32_t gain, pn, cents;
    if (note > 127 || vel == 0 || vel > 127 || note_snd[note] == 0xFF) return -1;
    s = note_snd[note];
    d = &SD_SND[s];
    if (d->choke)
        for (i = 0; i < SD_NVOICE; i++)
            if (V[i].on && V[i].choke == d->choke) V[i].rel = 1;
    for (i = 0; i < SD_NVOICE; i++) {
        if (!V[i].on) { slot = (int)i; break; }
        if (V[i].age < bage) { bage = V[i].age; best = i; }
    }
    if (slot < 0) slot = (int)best;           /* robar la voz mas antigua */
    v = &V[slot];
    cents = (int32_t)note_st[note] * 100 + tune_c[s];
    v->step = mulq16(((uint32_t)d->rate << 16) / SD_SR, pow2_cents(cents));
    gain = (int32_t)((velq15(vel) * (uint32_t)lvl[s]) / 127u);
    gain = (gain * MASTER) >> 15;
    pn = pan_[s] + 64;
    v->gl = (gain * SD_PANL[pn]) >> 15;
    v->gr = (gain * SD_PANR[pn]) >> 15;
    v->p = SD_PCM + d->off; v->len = d->len; v->idx = 0; v->frac = 0;
    v->env = 32767; v->rel = 0; v->on = 1; v->choke = d->choke; v->snd = (uint8_t)s; v->age = ++age_ctr;
    return slot;
}

void sd_all_off(void) { uint32_t i; for (i = 0; i < SD_NVOICE; i++) if (V[i].on) V[i].rel = 1; }
uint32_t sd_active(void) { uint32_t i, n = 0; for (i = 0; i < SD_NVOICE; i++) n += V[i].on; return n; }
void sd_set_tune(uint32_t s, int16_t c) { if (s < SD_NSND) tune_c[s] = c < -1200 ? -1200 : c > 1200 ? 1200 : c; }
void sd_set_level(uint32_t s, uint8_t l) { if (s < SD_NSND) lvl[s] = l > 127 ? 127 : l; }
void sd_set_pan(uint32_t s, int8_t p) { if (s < SD_NSND) pan_[s] = p < -64 ? -64 : p > 63 ? 63 : p; }

void sd_render(int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t k, i;
    for (k = 0; k < SD_NVOICE; k++) {
        sd_voice_t *v = &V[k];
        if (!v->on) continue;
        for (i = 0; i < n; i++) {
            int32_t a, b, s;
            if (v->idx + 1 >= v->len) { v->on = 0; break; }
            a = v->p[v->idx]; b = v->p[v->idx + 1];
            s = a + (((b - a) * (int32_t)(v->frac >> 1)) >> 15);   /* interpolacion lineal */
            if (v->rel) {
                v->env -= ENV_DEC;
                if (v->env <= 0) { v->on = 0; break; }
                s = (s * v->env) >> 15;
            }
            l[i] += (s * v->gl) >> 15;
            r[i] += (s * v->gr) >> 15;
            { uint32_t acc = (uint32_t)v->frac + v->step; v->idx += acc >> 16; v->frac = (uint16_t)acc; }
        }
    }
}

int sd_note_sound(uint8_t note) { return note < 128 && note_snd[note] != 0xFF ? (int)note_snd[note] : -1; }
