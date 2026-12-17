/* SPDX-License-Identifier: GPL-3.0-only */
/* Super Summer 16: motor de muestras de bateria de jazz + reproductor de patrones.
 * Solo enteros (sin float ni 64 bits), sin malloc, nada se ejecuta fuera de estas funciones:
 * se puede llamar desde la interrupcion de audio. Salida: suma en dos buffers int32 con escala
 * de 16 bits (+-32768 = fondo de escala). */
#ifndef SD16_H
#define SD16_H
#include <stdint.h>

/* Sin <string.h>: el firmware trae su propia libc.c (sin strncpy) y no queremos depender del toolchain. */
static inline void sd_zero(void *d, uint32_t n) { uint8_t *p = (uint8_t *)d; while (n--) *p++ = 0; }
static inline void sd_copy(void *d, const void *s, uint32_t n) { uint8_t *p = (uint8_t *)d; const uint8_t *q = (const uint8_t *)s; while (n--) *p++ = *q++; }

#define SD_SR     44100u
#define SD_NVOICE 12
#define SD_PPQN   96u                /* ticks por negra: 32 por corchea de tresillo */

typedef struct {
    uint32_t off, len;               /* posicion y largo en SD_PCM (muestras) */
    uint16_t rate;                   /* frecuencia de muestreo propia del sonido */
    uint8_t  note;                   /* nota GM (canal 10) que lo toca */
    uint8_t  choke;                  /* grupo de corte (0 = ninguno): el hi-hat cierra al hi-hat */
    uint8_t  level;                  /* 0..127 */
    int8_t   pan;                    /* -64..63 */
    const char *name;
} sd_snd_t;

void     sd_init(void);
int      sd_note_on(uint8_t note, uint8_t vel);   /* devuelve la voz usada o -1 */
void     sd_all_off(void);
uint32_t sd_active(void);                          /* voces sonando */
void     sd_set_tune(uint32_t snd, int16_t cents); /* afinacion por sonido */
void     sd_set_level(uint32_t snd, uint8_t level);
void     sd_set_pan(uint32_t snd, int8_t pan);
void     sd_render(int32_t *l, int32_t *r, uint32_t n);   /* solo voces */

int      sd_note_sound(uint8_t note);              /* indice del sonido de una nota GM, o -1 */
#endif
