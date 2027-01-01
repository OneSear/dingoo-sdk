#!/usr/bin/env python3
"""Fabrique les sons de essai_sons.app : fait.py <dossier de travail>. Il faut ffmpeg, avec libvorbis et libmp3lame.
ode.mod : l'Hymne à la joie de Beethoven (domaine public), en quatre voies, avec un glissement du volume à chaque note.
ode.ogg et ode.mp3 : le même morceau, calculé ici et encodé en 44 100 Hz stéréo.
boucle.ogg : un accord qui dure un nombre entier de périodes, pour entendre le moindre blanc quand il se répète."""
import math
import os
import struct
import subprocess
import sys

here, work = os.path.dirname(os.path.abspath(__file__)), sys.argv[1]
ROWS, TICKS = 64, 6  # une mesure de 4 temps fait 16 lignes ; une ligne dure 6 pas de 20 ms
PERIODS = {n + str(o): round(p / 2 ** (o - 1)) for o in (1, 2, 3) for n, p in
           zip(["C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"],
               [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453])}
MELODY = "E-3 E-3 F-3 G-3 G-3 F-3 E-3 D-3 C-3 C-3 D-3 E-3 D-3:6 C-3:2 C-3:8".split()
BASS = ["C-2", "G-2", "C-2", "G-2", "C-2", "G-2", "G-2", "C-2"]


def wave(harmonics):  # une période de 32 points sur 8 bits
    w = [sum(a * math.sin(2 * math.pi * h * i / 32) for h, a in harmonics) for i in range(32)]
    top = max(abs(v) for v in w)
    return [round(v / top * 100) for v in w]


SAMPLES = [wave([(1, 1), (2, .5), (3, .25), (4, .12)]), wave([(1, 1), (2, .3), (3, .3)])]
cells = [[None] * 4 for _ in range(ROWS)]  # (note, instrument, effet)
row = 0
for note in MELODY:
    name, _, length = note.partition(":")
    for k in range(int(length or 4)):
        cells[row + k][0] = cells[row + k][1] = (name if k == 0 else None, 1, 0xA02)
    row += int(length or 4)
for i, name in enumerate(BASS):
    for k in range(8):
        cells[8 * i + k][2] = cells[8 * i + k][3] = (name if k == 0 else None, 2, 0xA01)

mod = b"Hymne a la joie".ljust(20, b"\0")
for i in range(31):
    if i < 2:
        mod += [b"melodie", b"basse"][i].ljust(22, b"\0") + struct.pack(">HBBHH", 16, 0, [40, 48][i], 0, 16)
    else:
        mod += bytes(22) + struct.pack(">HBBHH", 0, 0, 0, 0, 1)
mod += bytes([1, 127]) + bytes(128) + b"M.K."
for line in cells:
    for note, instrument, effect in line:
        period = PERIODS[note] if note else 0
        number = instrument if note else 0
        mod += struct.pack(">HH", (number & 0xF0) << 8 | period, (number & 15) << 12 | effect)
for s in SAMPLES:
    mod += struct.pack("32b", *s)
open(os.path.join(here, "ode.mod"), "wb").write(mod)

RATE = 44100
left, right = [], []
voice = [[0, 0.0, 0, None] for _ in range(4)]  # position, pas, volume, forme
for line in cells:
    for tick in range(TICKS):
        for v, (note, instrument, effect) in zip(voice, line):
            if tick == 0 and note:
                v[:] = [0, 7093789.2 / (2 * PERIODS[note]) / RATE, [40, 48][instrument - 1], SAMPLES[instrument - 1]]
            elif tick:
                v[2] = max(0, v[2] - (effect & 15))
        for _ in range(RATE // 50):
            out = [0, 0]
            for n, v in enumerate(voice):
                i = int(v[0])
                f, a, b = v[0] - i, v[3][i % 32], v[3][(i + 1) % 32]
                out[n in (1, 2)] += (a + (b - a) * f) * v[2]
                v[0] += v[1]
            mix = [out[0] + out[1] / 3, out[1] + out[0] / 3]  # les deux côtés s'entendent un peu partout
            left.append(mix[0])
            right.append(mix[1])


def write(name, channels, rate):
    data = b"".join(struct.pack("<%dh" % len(channels), *(max(-32768, min(32767, round(c[i]))) for c in channels))
                    for i in range(len(channels[0])))
    head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, len(channels), rate,
                       rate * 2 * len(channels), 2 * len(channels), 16, b"data", len(data))
    path = os.path.join(work, name)
    open(path, "wb").write(head + data)
    return path


def encode(source, name, *options):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", source, "-map_metadata", "-1", "-fflags", "+bitexact", *options,
                    os.path.join(here, name)], check=True)


ode = write("ode.wav", [[1.4 * v for v in left], [1.4 * v for v in right]], RATE)
encode(ode, "ode.ogg", "-c:a", "libvorbis", "-q:a", "3")
encode(ode, "ode.mp3", "-c:a", "libmp3lame", "-q:a", "5")
# 2 s à 22 050 Hz : chaque note fait un nombre entier de périodes
chord = [sum(3500 * math.sin(2 * math.pi * f * i / 22050) for f in (262, 330, 392, 523)) for i in range(44100)]
encode(write("boucle.wav", [chord], 22050), "boucle.ogg", "-c:a", "libvorbis", "-q:a", "4")
