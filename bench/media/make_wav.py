"""Génère t.wav, le son de test : deux secondes de notes et de bruit synthétiques, sans droits d'auteur.

t.mp3 et t.ogg en ont été tirés avec LAME et oggenc (paquets lame et vorbis-tools de Debian 12) :
    python3 make_wav.py
    lame --quiet -b 128 -m j t.wav t.mp3
    oggenc -Q -q 4 t.wav -o t.ogg
ffmpeg.wav et sox.wav, au format IMA ADPCM, viennent de ffmpeg et de SoX :
    ffmpeg -i t.wav -t 0.4 -ac 1 -ar 22050 -c:a adpcm_ima_wav ffmpeg.wav
    sox -D t.wav -e ima-adpcm sox.wav trim 0 0.3
Les refaire avec d'autres versions de ces outils changerait les fichiers, donc les résultats de référence.
"""
import math
import random
import struct
import wave

RATE = 44100
random.seed(1)
samples = bytearray()
low = 0.0
for i in range(2 * RATE):
    t = i / RATE
    env = math.exp(-((t * 4) % 1.0) * 5)
    noise = random.uniform(-1, 1)
    low += 0.3 * (noise - low)
    left = (0.30 * math.sin(2 * math.pi * 220 * t) + 0.2 * math.sin(2 * math.pi * 554.4 * t)
            + 0.15 * math.sin(2 * math.pi * 1318.5 * t) * env + 0.25 * noise * env)
    right = (0.30 * math.sin(2 * math.pi * 329.6 * t) + 0.2 * math.sin(2 * math.pi * 880 * t) * env
             + 0.10 * math.sin(2 * math.pi * 3520 * t) + 0.25 * low * env)
    samples += struct.pack("<hh", *(int(max(-1, min(1, v)) * 30000) for v in (left, right)))
with wave.open("t.wav", "wb") as wav:
    wav.setnchannels(2)
    wav.setsampwidth(2)
    wav.setframerate(RATE)
    wav.writeframes(bytes(samples))
