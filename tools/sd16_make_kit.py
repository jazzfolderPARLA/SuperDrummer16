#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Super Summer 16: genera firmware/src/sd16/sd16_kit_data.h.

PROVISIONAL: los 16 sonidos son sintetizados aqui mismo (sin licencias) para probar el motor.
Para el kit real, sustituye kit_from_wavs() por tus WAV CC0 (ver el final del fichero).

  tools/sd16_make_kit.py                 escribe la cabecera y build/sd16/preview/*.wav
  tools/sd16_make_kit.py --wav DIR       (futuro) usa DIR/<nombre>.wav en vez del sintetizado

Formato: PCM de 16 bits, mono, frecuencia propia por sonido, todo en un solo array const.
"""
import math
import struct
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT_H = ROOT / "firmware" / "src" / "sd16" / "sd16_kit_data.h"
PREVIEW = ROOT / "build" / "sd16" / "preview"
rng = np.random.default_rng(16)


def t_of(sec, sr):
    return np.arange(int(sec * sr)) / sr


def lowpass(x, a):
    y = np.zeros_like(x)
    acc = 0.0
    for i, v in enumerate(x):
        acc += a * (v - acc)
        y[i] = acc
    return y


def highpass(x, a):
    return x - lowpass(x, a)


def env_exp(t, tau):
    return np.exp(-t / tau)


def fade_tail(x, n=128):
    x = x.copy()
    n = min(n, len(x))
    x[-n:] *= np.linspace(1, 0, n)
    return x


def kick(sr):
    t = t_of(0.45, sr)
    f = 50 + 90 * np.exp(-t / 0.03)
    ph = 2 * np.pi * np.cumsum(f) / sr
    x = np.sin(ph) * env_exp(t, 0.12)
    x += 0.25 * highpass(rng.standard_normal(len(t)), 0.5) * env_exp(t, 0.004)
    return x


def rim(sr):
    t = t_of(0.12, sr)
    return (np.sin(2 * np.pi * 1700 * t) * 0.6 + np.sin(2 * np.pi * 480 * t)) * env_exp(t, 0.012)


def snare(sr):
    t = t_of(0.35, sr)
    tone = np.sin(2 * np.pi * 190 * t) * env_exp(t, 0.05)
    nz = highpass(rng.standard_normal(len(t)), 0.25) * env_exp(t, 0.09)
    return 0.6 * tone + 0.8 * nz


def brush_tap(sr):
    t = t_of(0.16, sr)
    nz = lowpass(highpass(rng.standard_normal(len(t)), 0.3), 0.55)
    return nz * env_exp(t, 0.04)


def brush_sweep(sr):
    t = t_of(0.6, sr)
    nz = lowpass(highpass(rng.standard_normal(len(t)), 0.35), 0.5)
    a = np.minimum(t / 0.12, 1.0) * env_exp(np.maximum(t - 0.12, 0), 0.3)
    return nz * a * 0.7


def hat(sr, dur, tau, hp=0.8):
    t = t_of(dur, sr)
    nz = highpass(rng.standard_normal(len(t)), hp)
    for f in (3150, 4010, 5280, 7100):
        nz += 0.4 * np.sign(np.sin(2 * np.pi * f * t))
    return highpass(nz, 0.7) * env_exp(t, tau) * 0.5


def tom(sr, f0):
    t = t_of(0.5, sr)
    f = f0 * (1 + 0.5 * np.exp(-t / 0.04))
    return np.sin(2 * np.pi * np.cumsum(f) / sr) * env_exp(t, 0.16)


def cymbal(sr, dur, tau, partials, noise):
    t = t_of(dur, sr)
    x = np.zeros(len(t))
    for f, a in partials:
        x += a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28))
    x += noise * highpass(rng.standard_normal(len(t)), 0.6)
    return x * env_exp(t, tau)


def ride(sr):
    p = [(f, 0.3) for f in (2410, 3290, 4130, 5570, 7130)]
    x = cymbal(sr, 1.2, 0.45, p, 0.35)
    t = t_of(1.2, sr)
    return x + 0.5 * np.sin(2 * np.pi * 5800 * t) * env_exp(t, 0.03)


def ride_bell(sr):
    t = t_of(0.6, sr)
    x = sum(a * np.sin(2 * np.pi * f * t) for f, a in ((1380, 1.0), (2170, 0.6), (3560, 0.4), (5210, 0.25)))
    return x * env_exp(t, 0.35) * 0.5


def cowbell(sr):
    t = t_of(0.45, sr)
    x = np.sign(np.sin(2 * np.pi * 562 * t)) + np.sign(np.sin(2 * np.pi * 845 * t))
    return lowpass(x, 0.35) * env_exp(t, 0.12) * 0.5


# nota GM, nombre, frecuencia de muestreo, grupo de choke, nivel 0..127, pan -64..63, generador
SOUNDS = [
    (36, "KICK",       22050, 0, 110,   0, kick),
    (37, "RIM",        22050, 0,  90,  -8, rim),
    (38, "SNARE",      22050, 0, 105,   6, snare),
    (39, "BRUSH TAP",  22050, 0,  95,   6, brush_tap),
    (40, "BRUSH SWEEP", 22050, 0,  80,   6, brush_sweep),
    (42, "HAT CLOSED", 22050, 1,  80, -20, lambda sr: hat(sr, 0.08, 0.025)),
    (44, "HAT PEDAL",  22050, 1,  85, -20, lambda sr: hat(sr, 0.10, 0.03)),
    (46, "HAT OPEN",   22050, 1,  80, -20, lambda sr: hat(sr, 0.5, 0.16)),
    (43, "TOM LOW",    22050, 0,  95,  24, lambda sr: tom(sr, 95)),
    (47, "TOM MID",    22050, 0,  95,  10, lambda sr: tom(sr, 130)),
    (50, "TOM HIGH",   22050, 0,  95, -10, lambda sr: tom(sr, 175)),
    (49, "CRASH",      22050, 0,  85, -18, lambda sr: cymbal(sr, 1.2, 0.5, [(f, 0.2) for f in (2900, 3770, 4900, 6300)], 0.5)),
    (57, "SPLASH",     22050, 0,  80,  20, lambda sr: cymbal(sr, 0.6, 0.2, [(f, 0.2) for f in (3300, 4500, 6100)], 0.5)),
    (51, "RIDE",       32000, 0,  92,  18, ride),
    (53, "RIDE BELL",  22050, 0,  88,  18, ride_bell),
    (56, "COWBELL",    22050, 0,  85,  14, cowbell),
]


def to_i16(x, peak=0.92):
    x = fade_tail(x)
    m = float(np.max(np.abs(x))) or 1.0
    return np.round(x / m * peak * 32767).astype(np.int16)


def main():
    PREVIEW.mkdir(parents=True, exist_ok=True)
    OUT_H.parent.mkdir(parents=True, exist_ok=True)
    pcm, rows, off = [], [], 0
    for note, name, sr, choke, level, pan, gen in SOUNDS:
        s = to_i16(gen(sr))
        with wave.open(str(PREVIEW / (name.replace(" ", "_") + ".wav")), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(sr)
            w.writeframes(s.tobytes())
        rows.append((off, len(s), sr, note, choke, level, pan, name))
        pcm.append(s)
        off += len(s)
    pcm = np.concatenate(pcm)
    pan_l = [round(math.cos(i * math.pi / 2 / 127) * 32767) for i in range(128)]
    pan_r = [round(math.sin(i * math.pi / 2 / 127) * 32767) for i in range(128)]
    with open(OUT_H, "w") as f:
        f.write("/* GENERADO por tools/sd16_make_kit.py: no editar a mano. Kit PROVISIONAL (sonidos sinteticos de prueba). */\n")
        f.write(f"#define SD_NSND {len(rows)}\n#define SD_PCM_LEN {len(pcm)}u\n")
        f.write("static const sd_snd_t SD_SND[SD_NSND] = {\n")
        for o, n, sr, note, ch, lv, pan, name in rows:
            f.write(f'    {{ {o}u, {n}u, {sr}, {note}, {ch}, {lv}, {pan}, "{name}" }},\n')
        f.write("};\n")
        for nm, tab in (("SD_PANL", pan_l), ("SD_PANR", pan_r)):
            f.write(f"static const int16_t {nm}[128] = {{\n")
            for i in range(0, 128, 16):
                f.write("    " + ", ".join(str(v) for v in tab[i:i + 16]) + ",\n")
            f.write("};\n")
        f.write("static const int16_t SD_PCM[SD_PCM_LEN] = {\n")
        for i in range(0, len(pcm), 16):
            f.write("    " + ",".join(str(int(v)) for v in pcm[i:i + 16]) + ",\n")
        f.write("};\n")
    print(f"sd16_kit_data.h: {len(rows)} sonidos, {len(pcm)} muestras = {len(pcm) * 2} bytes de flash (PCM 16 bits)")
    for o, n, sr, note, ch, lv, pan, name in rows:
        print(f"  {name:12s} nota {note:3d}  {sr} Hz  {n / sr:5.2f} s  {n * 2:6d} B")


# Kit real (futuro): lee DIR/<nombre>.wav (mono o estereo, cualquier frecuencia), mezcla a mono,
# remuestrea a la frecuencia de SOUNDS y llama a to_i16(); el resto del fichero no cambia.

if __name__ == "__main__":
    main()
