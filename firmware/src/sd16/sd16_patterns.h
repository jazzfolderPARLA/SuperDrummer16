/* SPDX-License-Identifier: GPL-3.0-only */
/* Patrones de ejemplo, escritos en rejilla recta (96 ticks por negra, corchea = 48): el swing los
 * desplaza al reproducir. Notas GM: 36 bombo, 38 caja, 39 escobilla, 40 barrido, 42/44/46 hi-hat
 * cerrado/pedal/abierto, 51 ride, 53 campana, 56 cencerro, 43/47/50 toms. */
#define B(n) ((n) * 96u)
#define AND(n) ((n) * 96u + 48u)

/* 1. Ride clasico "spang-a-lang": negras + salto en el "y" de 2 y 4, pedal en 2 y 4, bombo pluma */
static const sq_ev_t PAT_RIDE[] = {
    {B(0),51,100},{B(1),51,84},{AND(1),51,70},{B(2),51,96},{B(3),51,84},{AND(3),51,70},
    {B(1),44,80},{B(3),44,80},
    {B(0),36,34},{B(1),36,30},{B(2),36,34},{B(3),36,30},
    {AND(2),38,42},{AND(0),38,26},
};
/* 2. Comping: ride + caja en sincopas + bombo de acento ocasional */
static const sq_ev_t PAT_COMP[] = {
    {B(0),51,98},{B(1),51,84},{AND(1),51,70},{B(2),51,96},{B(3),51,84},{AND(3),51,70},
    {B(1),44,80},{B(3),44,80},
    {B(0),36,30},{B(2),36,30},{AND(2),36,70},
    {AND(0),38,70},{AND(1),38,34},{B(3)+24,38,48},{AND(3),38,60},
};
/* 3. Balada con escobillas: barrido en 1 y 3, golpes de escobilla, pedal en 2 y 4 */
static const sq_ev_t PAT_BRUSH[] = {
    {B(0),40,70},{B(2),40,66},
    {B(1),39,60},{B(3),39,60},{AND(1),39,40},{AND(3),39,40},
    {B(1),44,70},{B(3),44,70},
    {B(0),36,28},{B(2),36,24},
};
/* 4. Dos compases: ride + fill de toms al final del segundo */
static const sq_ev_t PAT_FILL[] = {
    {B(0),51,100},{B(1),51,84},{AND(1),51,70},{B(2),51,96},{B(3),51,84},{AND(3),51,70},
    {B(4),51,100},{B(5),51,84},{AND(5),51,70},{B(6),51,96},{B(7),51,84},{AND(7),51,70},
    {B(1),44,80},{B(3),44,80},{B(5),44,80},{B(7),44,80},
    {B(0),36,34},{B(2),36,34},{B(4),36,34},{B(6),36,34},
    {B(7)+48,38,70},{B(7)+72,50,80},{B(7)+84,47,84},{B(7)+90,43,90},{B(8)-6,36,100},
};
#define NEV(a) ((uint16_t)(sizeof(a) / sizeof((a)[0])))
typedef struct { const char *name; uint16_t beats, n; const sq_ev_t *ev; } sq_factory_t;
static const sq_factory_t SQ_FACTORY[] = {
    {"SWING RIDE",   4, NEV(PAT_RIDE),  PAT_RIDE},
    {"COMPING",      4, NEV(PAT_COMP),  PAT_COMP},
    {"BRUSH BALLAD", 4, NEV(PAT_BRUSH), PAT_BRUSH},
    {"RIDE + FILL",  8, NEV(PAT_FILL),  PAT_FILL},
};
#define SQ_NFACTORY ((uint32_t)(sizeof SQ_FACTORY / sizeof SQ_FACTORY[0]))
