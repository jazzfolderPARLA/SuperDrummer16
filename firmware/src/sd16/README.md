# Super Summer 16 (prototipo): kit de jazz + secuenciador de UNA pista

**Todavia NO esta enganchado al firmware**: no cambia el build actual. Probado en el ordenador, no en el FM-1.

| Fichero | Para que |
| --- | --- |
| `sd16.h` / `sd16.c` | Motor de muestras: 12 voces, tono/nivel/pan por sonido, velocity, choke de hi-hat, mapa GM canal 10 |
| `sd16_seq.h` / `sd16_seq.c` | Secuenciador de una pista (todo el kit en un patron): 16 patrones, edicion por pasos, grabacion en vivo con cuantizacion, swing, undo, mute, guardar/cargar |
| `sd16_patterns.h` | 4 patrones de fabrica (ride, comping, escobillas, ride + fill) |
| `sd16_kit_data.h` | GENERADO por `tools/sd16_make_kit.py` (kit provisional sintetico, 373 KB en PCM 16 bits) |
| `tests/sd16_test.c` | Pruebas en PC; escribe WAV de demo |

Probar:
```
python3 tools/sd16_make_kit.py
mkdir -p build/sd16
gcc -O2 -Wall -Wextra -Wno-unused-function -Ifirmware/src/sd16 tests/sd16_test.c \
    firmware/src/sd16/sd16.c firmware/src/sd16/sd16_seq.c -o build/sd16_test
build/sd16_test build/sd16/demo
```

## Como funciona el secuenciador
- **Una pista**: cada evento lleva su nota GM (36 bombo, 38 caja, 51 ride...). Hasta `SQ_MAXEV` (192) eventos por patron, 1 a 32 negras, 96 ticks por negra.
- **Tiempo recto + swing al reproducir**: se guarda sin swing y el swing (50-75 %, 67 = tresillo) se aplica al sonar; se puede cambiar despues de grabar.
- **Edicion por pasos**: `sq_grid()` elige 16avos (24 ticks), corcheas, tresillos de corchea (32) o de semicorchea (16); `sq_step_toggle()` pone o quita.
- **Grabacion en vivo**: `sq_rec(1)` + `sq_hit(nota, vel)` mientras suena; cuantiza con `sq_quant()`, un golpe tardio cae en el 1 del bucle. `sq_undo()` deshace la ultima sesion o borrado.
- **Cambio de patron** en cola: `sq_select()` entra al terminar el patron actual.
- **Guardar/cargar**: `sq_pack()` / `sq_unpack()` con cabecera y CRC16 (rechaza paquetes corruptos sin tocar nada). Es el formato para flash, SysEx o una herramienta de ordenador.

## Limites y avisos
- `sq_unwarp` (de swing a recto) puede errar hasta 2 ticks (~10 ms a 120 BPM) **solo con cuantizacion apagada y swing alto**.
- Las funciones de edicion se llaman desde el bucle principal; `sq_run`/`sd_render`/`sq_hit` desde el audio.
- RAM: ~14 KB (16 patrones x 788 B + undo). Ajustable con `-DSQ_NPAT=` y `-DSQ_MAXEV=`. Codigo: ~5 KB el secuenciador.
- Flash: el kit provisional (373 KB) NO cabe en el hueco actual de la app; hay que decidir ADPCM/8 bits.
