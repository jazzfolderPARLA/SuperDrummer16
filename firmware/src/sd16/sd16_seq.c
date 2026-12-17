/* SPDX-License-Identifier: GPL-3.0-only */
/* Super Summer 16: secuenciador de una pista. Ver sd16_seq.h. */
#include "sd16_seq.h"
#include "sd16_patterns.h"

static sq_pat_t P[SQ_NPAT];
static sq_pat_t undo_pat;
static uint8_t  undo_slot = 0xFF;
static const uint8_t GT[SQ_G_N] = { 0, 24, 48, 32, 16 };     /* ticks por paso de cada rejilla */

static struct {
    uint8_t playing, rec, pat, next, grid, quant, dirty;
    uint32_t tick, cur, idx, left, acc, spt_q8, bpm, swing, mute;
} Q = { 0, 0, 0, 0, SQ_G_16, SQ_G_16, 1, 0, 0, 0, 0, 0, 0, 120, 50, 0 };

/* ---- tiempo ----
 * sq_unwarp no es exacta: con swing la segunda mitad de la corchea se comprime (varios ticks rectos caen en el
 * mismo tick con swing), asi que ida y vuelta puede errar hasta 2 ticks (~10 ms a 120 BPM). Con cuantizacion
 * (por defecto) el error desaparece; solo se nota con SQ_G_OFF y swing alto. */
uint32_t sq_warp(uint32_t t, uint32_t swing)
{
    uint32_t b = t % SQ_PPQN, base = t - b, S = SQ_PPQN * swing / 100u, half = SQ_PPQN / 2u;
    return base + (b < half ? (b * S) / half : S + ((b - half) * (SQ_PPQN - S)) / half);
}
uint32_t sq_unwarp(uint32_t t, uint32_t swing)
{
    uint32_t b = t % SQ_PPQN, base = t - b, S = SQ_PPQN * swing / 100u, half = SQ_PPQN / 2u;
    return base + (b < S ? (b * half + S / 2u) / S : half + ((b - S) * half + (SQ_PPQN - S) / 2u) / (SQ_PPQN - S));
}
void sq_tempo(uint32_t bpm)
{
    Q.bpm = bpm < 40 ? 40 : bpm > 240 ? 240 : bpm;
    Q.spt_q8 = (SD_SR * 60u * 256u) / (Q.bpm * SQ_PPQN);      /* muestras por tick en Q8: cabe en 32 bits */
}
void sq_swing(uint32_t pct) { Q.swing = pct < 50 ? 50 : pct > 75 ? 75 : pct; }
uint32_t sq_get_tempo(void) { return Q.bpm; }
uint32_t sq_get_swing(void) { return Q.swing; }
uint32_t sq_pos(void) { return Q.cur; }
uint32_t sq_playing(void) { return Q.playing; }

/* ---- patrones ---- */
static void name_set(char *d, const char *s)             /* hasta 12 caracteres + 0 */
{
    uint32_t i = 0;
    while (i < 12 && s[i]) { d[i] = s[i]; i++; }
    while (i < 13) d[i++] = 0;
}
static void pat_blank(sq_pat_t *p, uint32_t beats)
{
    sd_zero(p, sizeof *p);
    p->len = (uint16_t)(beats * SQ_PPQN);
}

void sq_init(void)
{
    uint32_t i, k;
    for (i = 0; i < SQ_NPAT; i++) {
        if (i < SQ_NFACTORY) {
            const sq_factory_t *f = &SQ_FACTORY[i];
            pat_blank(&P[i], f->beats);
            for (k = 0; k < f->n && k < SQ_MAXEV; k++) {      /* los de fabrica ya van ordenados por insercion */
                const sq_ev_t *e = &f->ev[k];
                uint32_t j = P[i].n;
                while (j && (P[i].ev[j - 1].tick > e->tick || (P[i].ev[j - 1].tick == e->tick && P[i].ev[j - 1].note > e->note))) {
                    P[i].ev[j] = P[i].ev[j - 1]; j--;
                }
                P[i].ev[j] = *e; P[i].n++;
            }
            name_set(P[i].name, f->name);
        } else {
            pat_blank(&P[i], 4);
            P[i].name[0] = 'U'; P[i].name[1] = (char)('0' + (i / 10) % 10); P[i].name[2] = (char)('0' + i % 10);
        }
    }
    undo_slot = 0xFF; Q.playing = Q.rec = 0; Q.pat = Q.next = 0; Q.dirty = 1;
    if (!Q.spt_q8) sq_tempo(Q.bpm);
}

const sq_pat_t *sq_pattern(uint32_t s) { return s < SQ_NPAT ? &P[s] : 0; }
uint32_t sq_current(void) { return Q.pat; }
uint32_t sq_queued(void) { return Q.next; }
void sq_set_name(uint32_t s, const char *name) { if (s < SQ_NPAT) name_set(P[s].name, name); }

static void snap(uint32_t s) { undo_pat = P[s]; undo_slot = (uint8_t)s; }

void sq_select(uint32_t s)
{
    if (s >= SQ_NPAT) return;
    if (!Q.playing) { Q.pat = Q.next = (uint8_t)s; Q.tick = 0; Q.dirty = 1; }
    else Q.next = (uint8_t)s;
}
void sq_clear(uint32_t s)
{
    if (s >= SQ_NPAT) return;
    snap(s); P[s].n = 0; Q.dirty = 1;
}
void sq_copy(uint32_t from, uint32_t to)
{
    char nm[13];
    if (from >= SQ_NPAT || to >= SQ_NPAT || from == to) return;
    snap(to); sd_copy(nm, P[to].name, 13); P[to] = P[from]; sd_copy(P[to].name, nm, 13); Q.dirty = 1;
}
void sq_set_beats(uint32_t s, uint32_t beats)
{
    uint32_t i, k = 0;
    if (s >= SQ_NPAT) return;
    beats = beats < 1 ? 1 : beats > SQ_MAXBEATS ? SQ_MAXBEATS : beats;
    P[s].len = (uint16_t)(beats * SQ_PPQN);
    for (i = 0; i < P[s].n; i++) if (P[s].ev[i].tick < P[s].len) P[s].ev[k++] = P[s].ev[i];
    P[s].n = (uint16_t)k;
    if (s == Q.pat && Q.tick >= P[s].len) Q.tick = 0;
    Q.dirty = 1;
}

/* inserta (o cambia la velocity si ya hay esa nota en ese tick), manteniendo el orden */
static int ins(sq_pat_t *p, uint32_t tick, uint8_t note, uint8_t vel)
{
    uint32_t i, j;
    for (i = 0; i < p->n; i++)
        if (p->ev[i].tick == tick && p->ev[i].note == note) { p->ev[i].vel = vel; Q.dirty = 1; return 0; }
    if (p->n >= SQ_MAXEV) return -1;
    j = p->n;
    while (j && (p->ev[j - 1].tick > tick || (p->ev[j - 1].tick == tick && p->ev[j - 1].note > note))) { p->ev[j] = p->ev[j - 1]; j--; }
    p->ev[j].tick = (uint16_t)tick; p->ev[j].note = note; p->ev[j].vel = vel; p->n++;
    Q.dirty = 1;
    return 1;
}
static void del(sq_pat_t *p, uint32_t i)
{
    for (; i + 1 < p->n; i++) p->ev[i] = p->ev[i + 1];
    p->n--; Q.dirty = 1;
}

/* ---- edicion por pasos ---- */
void sq_grid(uint32_t m) { if (m > SQ_G_OFF && m < SQ_G_N) Q.grid = (uint8_t)m; }
uint32_t sq_steps(uint32_t s) { return s < SQ_NPAT ? P[s].len / GT[Q.grid] : 0; }
int sq_step_toggle(uint32_t s, uint8_t note, uint32_t step, uint8_t vel)
{
    uint32_t tick, i;
    if (s >= SQ_NPAT || note > 127 || vel == 0 || vel > 127 || step >= sq_steps(s)) return -1;
    tick = step * GT[Q.grid];
    for (i = 0; i < P[s].n; i++)
        if (P[s].ev[i].tick == tick && P[s].ev[i].note == note) { del(&P[s], i); return 0; }
    return ins(&P[s], tick, note, vel) < 0 ? -1 : 1;
}
uint32_t sq_step_get(uint32_t s, uint8_t note, uint32_t step)
{
    uint32_t tick, i;
    if (s >= SQ_NPAT || step >= sq_steps(s)) return 0;
    tick = step * GT[Q.grid];
    for (i = 0; i < P[s].n; i++) if (P[s].ev[i].tick == tick && P[s].ev[i].note == note) return P[s].ev[i].vel;
    return 0;
}
void sq_clear_note(uint32_t s, uint8_t note)
{
    uint32_t i = 0;
    if (s >= SQ_NPAT) return;
    snap(s);
    while (i < P[s].n) { if (P[s].ev[i].note == note) del(&P[s], i); else i++; }
}

/* ---- grabacion ---- */
void sq_quant(uint32_t m) { if (m < SQ_G_N) Q.quant = (uint8_t)m; }
uint32_t sq_recording(void) { return Q.rec; }
void sq_rec(uint32_t on) { if (on && !Q.rec) snap(Q.pat); Q.rec = on ? 1 : 0; }
int sq_undo(void)
{
    if (undo_slot >= SQ_NPAT) return 0;
    P[undo_slot] = undo_pat; undo_slot = 0xFF; Q.dirty = 1;
    if (Q.tick >= P[Q.pat].len) Q.tick = 0;
    return 1;
}
void sq_hit(uint8_t note, uint8_t vel)
{
    sd_note_on(note, vel);
    if (Q.rec && Q.playing && vel && sd_note_sound(note) >= 0) {
        sq_pat_t *p = &P[Q.pat];
        uint32_t t = sq_unwarp(Q.cur, Q.swing), g = GT[Q.quant];
        if (g) { t = ((t + g / 2u) / g) * g; }
        if (t >= p->len) t = 0;                       /* un golpe tardio cae en el 1 del bucle */
        ins(p, t, note, vel);
    }
}
void sq_mute_mask(uint32_t m) { Q.mute = m; }

/* ---- transporte ---- */
void sq_start(void) { if (!Q.spt_q8) sq_tempo(Q.bpm); Q.tick = 0; Q.cur = 0; Q.idx = 0; Q.left = 0; Q.acc = 0; Q.dirty = 1; Q.playing = 1; }
void sq_stop(void) { Q.playing = 0; sd_all_off(); Q.pat = Q.next; Q.tick = 0; Q.dirty = 1; }

static void fire_tick(void)
{
    sq_pat_t *p = &P[Q.pat];
    if (Q.dirty) { Q.idx = 0; Q.dirty = 0; }
    while (Q.idx < p->n && sq_warp(p->ev[Q.idx].tick, Q.swing) < Q.tick) Q.idx++;   /* eventos ya pasados (editados por detras) */
    while (Q.idx < p->n && sq_warp(p->ev[Q.idx].tick, Q.swing) == Q.tick) {
        int s = sd_note_sound(p->ev[Q.idx].note);
        if (s >= 0 && !((Q.mute >> s) & 1u)) sd_note_on(p->ev[Q.idx].note, p->ev[Q.idx].vel);
        Q.idx++;
    }
    Q.cur = Q.tick;
    if (++Q.tick >= p->len) { Q.tick = 0; Q.idx = 0; Q.pat = Q.next; }
}

void sq_run(int32_t *l, int32_t *r, uint32_t n)
{
    if (!Q.playing) { sd_render(l, r, n); return; }
    while (n) {
        uint32_t c;
        if (!Q.left) { fire_tick(); Q.acc += Q.spt_q8; Q.left = Q.acc >> 8; Q.acc &= 255u; continue; }
        c = n < Q.left ? n : Q.left;
        sd_render(l, r, c);
        l += c; r += c; n -= c; Q.left -= c;
    }
}

/* ---- guardar / cargar ---- */
static uint16_t crc16(const uint8_t *d, uint32_t n)
{
    uint32_t c = 0xFFFFu, i, b;
    for (i = 0; i < n; i++) { c ^= (uint32_t)d[i] << 8; for (b = 0; b < 8; b++) c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1); c &= 0xFFFFu; }
    return (uint16_t)c;
}
uint32_t sq_pack(uint32_t s, uint8_t *o, uint32_t cap)
{
    uint32_t i, k = 0, need;
    if (s >= SQ_NPAT) return 0;
    need = 8u + 4u * P[s].n + 2u;
    if (cap < need) return 0;
    o[k++] = 'S'; o[k++] = 'D'; o[k++] = 'P'; o[k++] = 1;
    o[k++] = (uint8_t)P[s].len; o[k++] = (uint8_t)(P[s].len >> 8);
    o[k++] = (uint8_t)P[s].n;   o[k++] = (uint8_t)(P[s].n >> 8);
    for (i = 0; i < P[s].n; i++) {
        o[k++] = (uint8_t)P[s].ev[i].tick; o[k++] = (uint8_t)(P[s].ev[i].tick >> 8);
        o[k++] = P[s].ev[i].note; o[k++] = P[s].ev[i].vel;
    }
    { uint16_t c = crc16(o, k); o[k++] = (uint8_t)c; o[k++] = (uint8_t)(c >> 8); }
    return k;
}
int sq_unpack(uint32_t s, const uint8_t *in, uint32_t len)
{
    uint32_t n, tl, i, k = 8, prev_t = 0, prev_n = 0;
    static sq_pat_t tmp;                               /* nada se toca hasta validar todo */
    if (s >= SQ_NPAT || len < 10 || in[0] != 'S' || in[1] != 'D' || in[2] != 'P' || in[3] != 1) return -1;
    tl = in[4] | ((uint32_t)in[5] << 8); n = in[6] | ((uint32_t)in[7] << 8);
    if (tl < SQ_PPQN || tl > SQ_MAXBEATS * SQ_PPQN || tl % SQ_PPQN || n > SQ_MAXEV || len != 10u + 4u * n) return -2;
    if (crc16(in, len - 2) != (in[len - 2] | ((uint32_t)in[len - 1] << 8))) return -3;
    sd_zero(&tmp, sizeof tmp);
    tmp.len = (uint16_t)tl; tmp.n = (uint16_t)n;
    for (i = 0; i < n; i++, k += 4) {
        uint32_t t = in[k] | ((uint32_t)in[k + 1] << 8), nt = in[k + 2], v = in[k + 3];
        if (t >= tl || nt > 127 || v == 0 || v > 127) return -4;
        if (i && (t < prev_t || (t == prev_t && nt <= prev_n))) return -5;     /* orden estricto, sin duplicados */
        prev_t = t; prev_n = nt;
        tmp.ev[i].tick = (uint16_t)t; tmp.ev[i].note = (uint8_t)nt; tmp.ev[i].vel = (uint8_t)v;
    }
    sd_copy(tmp.name, P[s].name, 13);
    snap(s); P[s] = tmp; Q.dirty = 1;
    if (s == Q.pat && Q.tick >= P[s].len) Q.tick = 0;
    return 0;
}
