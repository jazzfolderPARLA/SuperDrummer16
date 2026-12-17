/* SPDX-License-Identifier: GPL-3.0-only */
/* Super Summer 16, pruebas en el ordenador (sin hardware): motor de muestras + secuenciador de una pista.
 *   gcc -O2 -Wall -Wextra -Wno-unused-function -Ifirmware/src/sd16 tests/sd16_test.c \
 *       firmware/src/sd16/sd16.c firmware/src/sd16/sd16_seq.c -o build/sd16_test
 *   build/sd16_test [prefijo]    escribe <prefijo>_<n>.wav (estereo 44,1 kHz) de cada patron de fabrica */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sd16_seq.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static void wav(const char *path, const int16_t *s, uint32_t frames)
{
    FILE *f = fopen(path, "wb");
    uint32_t dl = frames * 4, v32; uint16_t v16;
    if (!f) return;
    fwrite("RIFF", 1, 4, f); v32 = 36 + dl; fwrite(&v32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v32 = 16; fwrite(&v32, 4, 1, f); v16 = 1; fwrite(&v16, 2, 1, f); v16 = 2; fwrite(&v16, 2, 1, f);
    v32 = SD_SR; fwrite(&v32, 4, 1, f); v32 = SD_SR * 4; fwrite(&v32, 4, 1, f);
    v16 = 4; fwrite(&v16, 2, 1, f); v16 = 16; fwrite(&v16, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&dl, 4, 1, f); fwrite(s, 4, frames, f); fclose(f);
}
static int16_t clip(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }

static int32_t L[64], R[64];
/* renderiza n muestras por bloques de 64 con el secuenciador; devuelve el pico */
static int32_t run(uint32_t n, int16_t *out)
{
    uint32_t done = 0, i; int32_t pk = 0;
    while (done < n) {
        uint32_t b = n - done < 64 ? n - done : 64;
        memset(L, 0, sizeof L); memset(R, 0, sizeof R);
        sq_run(L, R, b);
        for (i = 0; i < b; i++) {
            int32_t a = abs(L[i]); if (a > pk) pk = a;
            if (out) { out[(done + i) * 2] = clip(L[i]); out[(done + i) * 2 + 1] = clip(R[i]); }
        }
        done += b;
    }
    return pk;
}
static void fresh(void) { sd_init(); sq_init(); sq_tempo(120); sq_swing(50); sq_quant(SQ_G_16); sq_grid(SQ_G_16); sq_mute_mask(0); }

int main(int argc, char **argv)
{
    uint32_t i, s;

    /* ---- tiempo: swing <-> recto ---- */
    CHECK(sq_warp(48, 50) == 48 && sq_warp(48, 67) == 64, "swing 50/67 mal");
    for (s = 50; s <= 75; s++)
        for (i = 0; i < 768; i++) {
            int32_t d = (int32_t)sq_unwarp(sq_warp(i, s), s) - (int32_t)i;
            CHECK(d >= -2 && d <= 2, "warp/unwarp swing %u tick %u: %d", s, i, d);
            if (i) CHECK(sq_warp(i, s) >= sq_warp(i - 1, s), "warp no monotono");
        }

    /* ---- motor: polifonia, choke, alias ---- */
    sd_init();
    for (i = 0; i < 40; i++) sd_note_on(51, 100);
    CHECK(sd_active() <= SD_NVOICE, "mas voces que SD_NVOICE");
    sd_init(); sd_note_on(46, 100); sd_note_on(42, 100);
    for (i = 0; i < 4; i++) { memset(L, 0, sizeof L); memset(R, 0, sizeof R); sd_render(L, R, 64); }
    CHECK(sd_active() == 1, "hi-hat cerrado no corto al abierto");
    CHECK(sd_note_on(41, 100) >= 0 && sd_note_on(35, 100) >= 0, "alias de tom/bombo");
    CHECK(sd_note_on(1, 100) < 0 && sd_note_on(36, 0) < 0, "notas invalidas aceptadas");

    /* ---- patrones de fabrica ---- */
    fresh();
    for (i = 0; i < SQ_NPAT; i++) {
        const sq_pat_t *p = sq_pattern(i);
        uint32_t k;
        CHECK(p->len >= 96 && p->len <= 32 * 96 && p->len % 96 == 0, "len mal en %u", i);
        for (k = 1; k < p->n; k++)
            CHECK(p->ev[k].tick > p->ev[k - 1].tick || (p->ev[k].tick == p->ev[k - 1].tick && p->ev[k].note > p->ev[k - 1].note), "orden mal en %u", i);
    }
    CHECK(sq_pattern(0)->n == 14 && sq_pattern(4)->n == 0 && sq_pattern(3)->len == 8 * 96, "contenido de fabrica");

    /* ---- edicion por pasos ---- */
    fresh();
    CHECK(sq_steps(5) == 16, "16 pasos en 4 negras");
    CHECK(sq_step_toggle(5, 36, 0, 100) == 1 && sq_step_toggle(5, 38, 4, 90) == 1 && sq_step_toggle(5, 36, 8, 100) == 1, "poner pasos");
    CHECK(sq_step_get(5, 38, 4) == 90 && sq_step_get(5, 38, 5) == 0, "leer pasos");
    CHECK(sq_pattern(5)->ev[1].tick == 96 && sq_pattern(5)->n == 3, "tick del paso 4");
    CHECK(sq_step_toggle(5, 38, 4, 90) == 0 && sq_pattern(5)->n == 2, "quitar paso");
    sq_grid(SQ_G_16T); CHECK(sq_steps(5) == 24, "24 pasos en rejilla de tresillo de semicorchea");
    CHECK(sq_step_toggle(5, 42, 23, 70) == 1 && sq_pattern(5)->ev[sq_pattern(5)->n - 1].tick == 23 * 16, "paso de tresillo");
    CHECK(sq_step_toggle(5, 42, 99, 70) == -1 && sq_step_toggle(5, 200, 0, 70) == -1 && sq_step_toggle(5, 42, 0, 0) == -1, "pasos invalidos");
    sq_grid(SQ_G_16);
    sq_clear(6);
    for (i = 0; i < 20; i++) sq_step_toggle(6, (uint8_t)(36 + i), 0, 80);                  /* 20 notas en el mismo paso */
    CHECK(sq_pattern(6)->n == 20, "20 notas distintas en un paso (%u)", sq_pattern(6)->n);
    sq_step_toggle(6, 36, 0, 80);
    CHECK(sq_pattern(6)->n == 19, "volver a pulsar quita la nota");
    sq_clear(6); sq_set_beats(6, 32); sq_grid(SQ_G_16T);
    for (i = 0; i < 32 * 6; i++) sq_step_toggle(6, (uint8_t)(36 + i % 20), i, 80);
    CHECK(sq_pattern(6)->n == SQ_MAXEV, "no llego a la capacidad (%u)", sq_pattern(6)->n);
    CHECK(sq_step_toggle(6, 77, 0, 80) == -1 && sq_pattern(6)->n == SQ_MAXEV, "patron lleno acepta mas");
    sq_grid(SQ_G_16);

    /* ---- longitud y borrado ---- */
    fresh(); sq_copy(3, 7);
    CHECK(sq_pattern(7)->n == sq_pattern(3)->n && strcmp(sq_pattern(7)->name, "U07") == 0, "copiar (conserva el nombre del destino)");
    sq_set_beats(7, 4);
    CHECK(sq_pattern(7)->len == 384 && sq_pattern(7)->ev[sq_pattern(7)->n - 1].tick < 384, "acortar quita eventos fuera");
    sq_clear_note(7, 51);
    for (i = 0; i < sq_pattern(7)->n; i++) CHECK(sq_pattern(7)->ev[i].note != 51, "clear_note dejo un ride");
    CHECK(sq_undo() == 1 && sq_pattern(7)->n > 0, "undo de clear_note");

    /* ---- grabacion en vivo y cuantizacion ---- */
    fresh(); sq_select(8); sq_swing(67); sq_tempo(120); sq_start(); sq_rec(1);
    run(30000, 0);                                  /* ~0,68 s: unos 130 ticks */
    {
        uint32_t t0 = sq_pos(), got = 0, k;
        sq_hit(38, 100);
        CHECK(sq_pattern(8)->n == 1, "el golpe no se grabo");
        { uint32_t want = (sq_unwarp(t0, 67) + 12) / 24 * 24; CHECK(sq_pattern(8)->ev[0].tick == want, "cuantizado a %u, esperaba %u", sq_pattern(8)->ev[0].tick, want); }
        sq_quant(SQ_G_OFF); sq_hit(42, 90);
        for (k = 0; k < sq_pattern(8)->n; k++) if (sq_pattern(8)->ev[k].note == 42) got = sq_pattern(8)->ev[k].tick;
        CHECK(got == sq_unwarp(sq_pos(), 67), "sin cuantizar guarda el tick recto");
    }
    sq_rec(0); sq_hit(46, 80);
    CHECK(sq_pattern(8)->n == 2, "grabo con REC apagado");
    CHECK(sq_undo() == 1 && sq_pattern(8)->n == 0, "undo de la sesion de grabacion");
    sq_stop();

    /* golpe tardio: redondea al 1 del bucle */
    fresh(); sq_select(8); sq_start(); sq_rec(1);
    run((uint32_t)(44100.0 * 60 / 120 * 4 - 40), 0);        /* justo antes del final del compas */
    sq_hit(36, 100);
    CHECK(sq_pattern(8)->n == 1 && sq_pattern(8)->ev[0].tick == 0, "golpe tardio no cae en 0 (tick %u)", sq_pattern(8)->ev[0].tick);
    sq_stop();

    /* ---- reproduccion: tiempos exactos con swing ---- */
    fresh(); sq_select(9); sq_step_toggle(9, 37, 0, 120); sq_step_toggle(9, 37, 2, 120);      /* rim en 0 y en la corchea */
    sq_swing(67); sq_tempo(120); sq_start();
    {
        static int16_t buf[44100 * 2];
        uint32_t first = 0, second = 0, k;
        run(44100, buf);
        for (k = 0; k < 44100 && !first; k++) if (abs(buf[k * 2]) > 300) first = k;
        for (k = 6000; k < 44100 && !second; k++) if (abs(buf[k * 2]) > 300) second = k;
        printf("rim: 1.o en %u, 2.o en %u (esperado ~%u)\n", first, second, (uint32_t)(64 * 229.6875));
        CHECK(first < 40 && second > 14700 - 40 && second < 14700 + 40, "swing 67: el 2.o golpe deberia caer en 14700, cayo en %u", second);
    }
    sq_stop();

    /* ---- cambio de patron en cola, mute ---- */
    fresh(); sq_select(0); sq_start(); sq_select(2);
    CHECK(sq_current() == 0 && sq_queued() == 2, "la cola no espera al final");
    run((uint32_t)(44100.0 * 2) + 500, 0);                    /* 2 s a 120 = un compas */
    CHECK(sq_current() == 2, "no entro el patron en cola");
    sq_stop();
    fresh(); sq_select(0); sq_mute_mask(0xFFFF); sq_start();
    CHECK(run(44100, 0) == 0, "con todo en mute suena algo");
    sq_stop();

    /* ---- guardar / cargar ---- */
    fresh();
    {
        uint8_t buf[SQ_PACK_MAX], bad[SQ_PACK_MAX]; uint32_t n;
        n = sq_pack(0, buf, sizeof buf);
        CHECK(n == 10u + 4u * sq_pattern(0)->n, "tamano del paquete");
        CHECK(sq_pack(0, buf, 8) == 0, "empaquetar con buffer pequeno");
        sq_copy(0, 10); sq_clear(10);
        CHECK(sq_unpack(10, buf, n) == 0 && sq_pattern(10)->n == sq_pattern(0)->n, "cargar");
        CHECK(memcmp(sq_pattern(10)->ev, sq_pattern(0)->ev, 4 * sq_pattern(0)->n) == 0, "los eventos no coinciden");
        memcpy(bad, buf, n); bad[9] ^= 0x40;
        CHECK(sq_unpack(11, bad, n) == -3 && sq_pattern(11)->n == 0, "crc mal aceptado");
        memcpy(bad, buf, n); bad[4] = 0; bad[5] = 0;
        CHECK(sq_unpack(11, bad, n) == -2 && sq_pattern(11)->n == 0, "longitud 0 aceptada");
        CHECK(sq_unpack(11, buf, n - 1) < 0 && sq_unpack(99, buf, n) < 0, "paquete corto o slot malo");
    }

    /* ---- demo: cada patron de fabrica, 4 repeticiones a 140 con swing 62 ---- */
    for (s = 0; s < 4; s++) {
        uint32_t frames = (uint32_t)(sq_pattern(s)->len / 96.0 * 60.0 / 140.0 * 4 * SD_SR);
        int16_t *out = calloc(frames, 4);
        int32_t pk;
        fresh(); sq_tempo(140); sq_swing(62); sq_select(s); sq_start();
        pk = run(frames, out);
        printf("patron %-13s %2u eventos, %5.1f s, pico %5d\n", sq_pattern(s)->name, sq_pattern(s)->n, frames / (double)SD_SR, pk);
        CHECK(pk > 2000 && pk < 32768, "pico fuera de rango en %s", sq_pattern(s)->name);
        if (argc > 1) { char nm[256]; snprintf(nm, sizeof nm, "%s_%u.wav", argv[1], s + 1); wav(nm, out, frames); }
        free(out); sq_stop();
    }
    printf(fails ? "%d FALLOS\n" : "TODO BIEN (%d fallos)\n", fails);
    return fails != 0;
}
