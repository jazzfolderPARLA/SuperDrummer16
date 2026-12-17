/* SPDX-License-Identifier: GPL-3.0-only */
/* Super Summer 16: secuenciador de UNA pista para el kit de bateria.
 * Una pista = un patron con todos los sonidos del kit (cada evento lleva su nota GM). 16 patrones en RAM
 * (los 4 primeros vienen de fabrica), 1..32 negras por patron, 96 ticks por negra.
 * Los eventos se guardan en tiempo RECTO (sin swing); el swing se aplica solo al reproducir, asi que se
 * puede cambiar despues de grabar. Solo enteros, sin malloc: apto para la interrupcion de audio, salvo
 * las funciones de edicion, que deben llamarse desde el bucle principal (o con el audio bloqueado).
 * RAM: SQ_NPAT * (SQ_MAXEV * 4 + 20) bytes (16 * 788 = 12,6 KB por defecto); se ajusta con -D. */
#ifndef SD16_SEQ_H
#define SD16_SEQ_H
#include "sd16.h"

#ifndef SQ_NPAT
#define SQ_NPAT   16
#endif
#ifndef SQ_MAXEV
#define SQ_MAXEV  192
#endif
#define SQ_PPQN      96u
#define SQ_MAXBEATS  32u
#define SQ_PACK_MAX  (10u + 4u * SQ_MAXEV)

typedef struct { uint16_t tick; uint8_t note, vel; } sq_ev_t;           /* ordenados por tick (y nota) */
typedef struct { uint16_t len, n; char name[13]; sq_ev_t ev[SQ_MAXEV]; } sq_pat_t;   /* len en ticks */

enum { SQ_G_OFF, SQ_G_16, SQ_G_8, SQ_G_8T, SQ_G_16T, SQ_G_N };         /* rejilla / cuantizacion */

void     sq_init(void);                          /* patrones de fabrica en 0..3, el resto vacios (4 negras) */

/* transporte */
void     sq_start(void);                         /* desde el principio del patron actual */
void     sq_stop(void);
uint32_t sq_playing(void);
void     sq_tempo(uint32_t bpm);                 /* 40..240 */
void     sq_swing(uint32_t pct);                 /* 50 recto .. 75; 67 = tresillo */
uint32_t sq_get_tempo(void);
uint32_t sq_get_swing(void);
uint32_t sq_pos(void);                           /* tick del patron que acaba de sonar (para los LED) */
void     sq_run(int32_t *l, int32_t *r, uint32_t n);   /* secuenciador + voces; suma en l y r */

/* patrones */
void     sq_select(uint32_t slot);               /* parado: ya; sonando: al terminar el patron */
uint32_t sq_current(void);
uint32_t sq_queued(void);                        /* el que entrara al final (= current si ninguno) */
const sq_pat_t *sq_pattern(uint32_t slot);
void     sq_clear(uint32_t slot);
void     sq_copy(uint32_t from, uint32_t to);
void     sq_set_beats(uint32_t slot, uint32_t beats);   /* 1..32; quita los eventos que quedan fuera */
void     sq_set_name(uint32_t slot, const char *name);

/* edicion por pasos (tiempo recto) */
void     sq_grid(uint32_t mode);                 /* SQ_G_16 (24 ticks), SQ_G_8, SQ_G_8T (32), SQ_G_16T (16) */
uint32_t sq_steps(uint32_t slot);                /* pasos que caben en el patron con la rejilla actual */
int      sq_step_toggle(uint32_t slot, uint8_t note, uint32_t step, uint8_t vel);  /* 1 pone, 0 quita, -1 lleno */
uint32_t sq_step_get(uint32_t slot, uint8_t note, uint32_t step);                  /* velocity o 0 */
void     sq_clear_note(uint32_t slot, uint8_t note);    /* borra un sonido de todo el patron (con undo) */

/* grabacion en vivo */
void     sq_quant(uint32_t mode);                /* SQ_G_OFF = sin cuantizar */
void     sq_rec(uint32_t on);                    /* al armar guarda una copia para sq_undo */
uint32_t sq_recording(void);
void     sq_hit(uint8_t note, uint8_t vel);      /* un pad/nota MIDI: suena y, si REC y sonando, se graba */
int      sq_undo(void);                          /* devuelve 1 si restauro algo */

/* silencios (por indice de sonido) */
void     sq_mute_mask(uint32_t mask);

/* guardar / cargar (flash, SysEx, archivo): 'S','D','P',1, len u16, n u16, n * (tick u16, nota, vel), crc16 u16 */
uint32_t sq_pack(uint32_t slot, uint8_t *out, uint32_t cap);   /* bytes escritos, 0 si no cabe */
int      sq_unpack(uint32_t slot, const uint8_t *in, uint32_t len);   /* 0 bien, <0 error (nada se toca) */

/* tiempo recto <-> tiempo con swing (publicas para los tests) */
uint32_t sq_warp(uint32_t tick, uint32_t swing);
uint32_t sq_unwarp(uint32_t tick, uint32_t swing);
#endif
