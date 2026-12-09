"""Synthesizes the game's sound effects into assets/sounds/*.wav.

Standard library only. Usage:  python tools/gen_sounds.py
The generated WAVs are committed, so this only needs re-running to change them.
Sounds with several variants are numbered (name1.wav, name2.wav, ...); the game
picks one at random. The list must match the table in src/core/Audio.cpp.
"""

import math
import os
import random
import struct
import wave

RATE = 32000
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "sounds")
rng = random.Random(5)
TAU = 2.0 * math.pi


# ---- Basics -------------------------------------------------------------------

def n(seconds):
    return int(seconds * RATE)


def save(name, samples, peak=0.85):
    """Normalizes to `peak`, fades the last few ms (no clicks) and writes 16-bit mono."""
    top = max(1e-6, max(abs(s) for s in samples))
    gain = peak / top
    fade = min(len(samples), n(0.008))
    data = bytearray()
    for i, s in enumerate(samples):
        left = len(samples) - i
        k = left / fade if left < fade else 1.0
        data += struct.pack("<h", int(max(-1.0, min(1.0, s * gain * k)) * 32767))
    with wave.open(os.path.join(OUT_DIR, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(data))


def noise(seconds):
    return [rng.uniform(-1, 1) for _ in range(n(seconds))]


def value(f, i):
    return f(i / RATE) if callable(f) else f


def tone(freq, seconds, shape="sine"):
    """Oscillator; `freq` may be a function of time in seconds."""
    out, phase = [], 0.0
    for i in range(n(seconds)):
        phase = (phase + value(freq, i) / RATE) % 1.0
        if shape == "sine":
            out.append(math.sin(TAU * phase))
        elif shape == "tri":
            out.append(4.0 * abs(phase - 0.5) - 1.0)
        elif shape == "saw":
            out.append(2.0 * phase - 1.0)
        else:  # square
            out.append(1.0 if phase < 0.5 else -1.0)
    return out


def lowpass(x, cutoff):
    out, y = [], 0.0
    for i, s in enumerate(x):
        y += (1.0 - math.exp(-TAU * value(cutoff, i) / RATE)) * (s - y)
        out.append(y)
    return out


def highpass(x, cutoff):
    return [s - l for s, l in zip(x, lowpass(x, cutoff))]


def bandpass(x, freq, q):
    """Biquad band-pass (RBJ cookbook), used as a vocal formant."""
    w0 = TAU * freq / RATE
    alpha = math.sin(w0) / (2.0 * q)
    b0, a0, a1, a2 = alpha, 1.0 + alpha, -2.0 * math.cos(w0), 1.0 - alpha
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for s in x:
        y = (b0 * s - b0 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1 = x1, s
        y2, y1 = y1, y
        out.append(y)
    return out


# ---- Envelopes and mixing ------------------------------------------------------

def env(x, attack=0.002, decay=0.0):
    """Linear attack followed by an exponential decay (rate per second)."""
    a = max(1, n(attack))
    return [s * min(1.0, i / a) * math.exp(-decay * max(0, i - a) / RATE) for i, s in enumerate(x)]


def shape(x, attack, release):
    """Swell in and fade out, for sustained sounds."""
    a, r, c = max(1, n(attack)), max(1, n(release)), len(x)
    return [s * min(1.0, i / a) * min(1.0, (c - i) / r) for i, s in enumerate(x)]


def mix(*layers):
    """mix((track, gain, start_seconds), ...)"""
    length = max(len(t) + n(at) for t, _, at in layers)
    out = [0.0] * length
    for track, gain, at in layers:
        offset = n(at)
        for i, s in enumerate(track):
            out[offset + i] += s * gain
    return out


def reverb(x, amount=0.25, tail=0.35, size=1.0):
    """A few feedback delays: enough to give a sound some space."""
    x = x + [0.0] * n(tail)
    wet = [0.0] * len(x)
    for delay, feedback in ((0.0297, 0.62), (0.0371, 0.58), (0.0411, 0.55), (0.0437, 0.5)):
        d = n(delay * size)
        buf = [0.0] * len(x)
        for i in range(len(x)):
            buf[i] = x[i] + (buf[i - d] * feedback if i >= d else 0.0)
            if i >= d:
                wet[i] += buf[i - d] * 0.25
    wet = lowpass(wet, 3500)
    return [s + w * amount for s, w in zip(x, wet)]


def drive(x, amount):
    return [math.tanh(s * amount) for s in x]


def bell(freqs, seconds, decay):
    """Inharmonic partials with individual decays: coins, chimes, bells."""
    layers = []
    for i, f in enumerate(freqs):
        layers.append((env(tone(f, seconds), 0.001, decay * (1.0 + 0.45 * i)), 1.0 / (1.0 + 0.5 * i), 0.0))
    return mix(*layers)


def notes(freqs, step, length, wave_shape="tri", decay=7.0, cutoff=4000):
    layers = []
    for i, f in enumerate(freqs):
        t = mix((tone(f, length, wave_shape), 1.0, 0), (tone(f * 2.003, length), 0.25, 0))
        layers.append((env(lowpass(t, cutoff), 0.008, decay), 1.0, i * step))
    return mix(*layers)


def brass(freq, seconds, cutoff=1600):
    voices = mix((tone(freq, seconds, "saw"), 0.5, 0), (tone(freq * 1.006, seconds, "saw"), 0.5, 0),
                 (tone(freq * 0.5, seconds, "saw"), 0.25, 0))
    return shape(lowpass(voices, lambda t: 500 + cutoff * min(1.0, t * 8)), 0.04, 0.12)


def voice(pitch, formants, seconds, rough=0.12, tremolo=0.0):
    """A throaty voice: a jittery sawtooth (the vocal cords) through formants."""
    jitter = [0.0]
    for _ in range(int(seconds * 60) + 2):
        jitter.append(rng.uniform(-1, 1))

    def f(t):
        k = t * 60
        i = int(k)
        wobble = jitter[i] + (jitter[i + 1] - jitter[i]) * (k - i)
        return value_at(pitch, t) * (1.0 + rough * wobble)

    source = mix((tone(f, seconds, "saw"), 1.0, 0), (highpass(noise(seconds), 800), rough * 1.5, 0))
    body = mix(*[(bandpass(source, hz, q), gain, 0) for hz, q, gain in formants])
    if tremolo:
        body = [s * (1.0 - tremolo * 0.5 * (1.0 + math.sin(TAU * 11 * i / RATE))) for i, s in enumerate(body)]
    return body


def value_at(f, t):
    return f(t) if callable(f) else f


# ---- The sounds ----------------------------------------------------------------

def interface():
    save("ui_hover", env(tone(lambda t: 1500 + 2500 * t, 0.035), 0.004, 120), 0.35)
    save("ui_click", mix((env(tone(820, 0.07), 0.001, 70), 1.0, 0), (env(highpass(noise(0.02), 2500), 0.001, 250), 0.35, 0),
                         (env(tone(1240, 0.05), 0.001, 90), 0.4, 0.012)), 0.6)
    save("ui_back", notes([640, 430], 0.055, 0.1, "sine", 30), 0.5)
    buzz = env(lowpass(tone(150, 0.09, "square"), 900), 0.004, 12)
    save("denied", mix((buzz, 1.0, 0), (buzz, 0.9, 0.11)), 0.55)
    save("select", mix((env(tone(520, 0.08, "tri"), 0.002, 45), 1.0, 0), (env(tone(780, 0.1, "tri"), 0.002, 35), 0.8, 0.045)), 0.5)


def economy():
    save("place", mix((env(tone(lambda t: 170 - 420 * t, 0.2), 0.002, 22), 1.0, 0),
                      (env(lowpass(noise(0.16), 1800), 0.002, 30), 0.7, 0),
                      (bell([950, 1520], 0.12, 40), 0.18, 0.03)), 0.8)
    save("upgrade", reverb(mix((notes([523, 659, 784, 1047], 0.065, 0.22, "tri", 11), 1.0, 0),
                               (env(highpass(noise(0.35), 5000), 0.1, 9), 0.12, 0.05)), 0.2, 0.25), 0.7)
    save("upgrade_max", reverb(mix((notes([392, 523, 659, 784], 0.07, 0.3, "tri", 7), 0.8, 0),
                                   (brass(523, 0.55), 0.35, 0.28), (brass(659, 0.55), 0.3, 0.28), (brass(784, 0.55), 0.3, 0.28),
                                   (bell([2093, 3136, 4186], 0.7, 5), 0.25, 0.3)), 0.3, 0.45), 0.8)
    coin = lambda f: bell([f, f * 1.52, f * 2.31], 0.22, 16)
    save("sell", mix((coin(1650), 1.0, 0), (coin(2100), 0.8, 0.065), (coin(1850), 0.7, 0.125), (coin(2450), 0.6, 0.19)), 0.65)
    save("coin", mix((env(tone(1975, 0.05), 0.001, 30), 0.8, 0), (bell([2637, 3950], 0.2, 18), 1.0, 0.045)), 0.55)
    save("payday", reverb(mix((env(highpass(noise(0.05), 1500), 0.001, 90), 0.8, 0), (env(tone(220, 0.08, "square"), 0.001, 50), 0.3, 0.03),
                              (bell([2093, 2637, 3520, 4400], 0.8, 5), 0.9, 0.11),
                              *[(coin(rng.uniform(1500, 2600)), 0.35, 0.2 + i * 0.055) for i in range(10)]), 0.2, 0.3), 0.8)


def guns():
    def shot(length, crack_cut, decay, body_freq, body_amt, tail=0.0):
        crack = env(mix((highpass(lowpass(noise(length), crack_cut), 300), 1.0, 0)), 0.0008, decay)
        body = env(tone(lambda t: body_freq * math.exp(-t * 14) + 45, length), 0.001, decay * 0.6)
        snap = env(highpass(noise(0.012), 3000), 0.0005, 260)
        dry = drive(mix((crack, 1.0, 0), (body, body_amt, 0), (snap, 0.7, 0)), 1.6)
        return reverb(dry, tail, 0.18) if tail else dry

    for i in range(2):
        save("shot_pistol%d" % (i + 1), shot(0.15, 4200 + 500 * i, 32, 230 + 30 * i, 0.8, 0.16), 0.7)
    for i in range(3):
        save("shot_rifle%d" % (i + 1), shot(0.09, 4800 + 400 * i, 48, 200 + 18 * i, 0.7), 0.65)
    save("shot_sniper", reverb(mix((shot(0.4, 6500, 13, 260, 1.4), 1.0, 0), (env(lowpass(noise(0.5), 700), 0.02, 7), 0.5, 0.01)),
                               0.35, 0.45, 1.6), 0.85)
    save("marked_shot", reverb(mix((shot(0.5, 7500, 11, 300, 1.6), 1.0, 0.05),
                                   (env(tone(lambda t: 2600 * math.exp(-t * 7) + 180, 0.55, "saw"), 0.002, 6), 0.35, 0.05),
                                   (env(tone(lambda t: 600 + 5000 * t, 0.06), 0.01, 10), 0.4, 0)), 0.4, 0.5, 1.7), 0.9)


def explosions():
    for i in range(2):
        boom = env(lowpass(noise(1.1), lambda t: 2600 * math.exp(-t * (5 + i)) + 140), 0.002, 3.6)
        sub = env(tone(lambda t: (72 + 10 * i) * math.exp(-t * 1.6), 1.1), 0.003, 3.4)
        crack = env(noise(0.04), 0.001, 90)
        debris = env(highpass(noise(0.9), 1800), 0.15, 5)
        debris = [s if rng.random() > 0.965 else s * 0.05 for s in debris]
        save("explosion%d" % (i + 1), reverb(drive(mix((boom, 1.4, 0), (sub, 1.0, 0), (crack, 0.8, 0), (debris, 0.8, 0.08)), 1.5),
                                             0.22, 0.3, 1.5), 0.85)
    save("grenade_throw", mix((env(tone(lambda t: 260 * math.exp(-t * 18) + 70, 0.18), 0.002, 20), 1.0, 0),
                              (env(bandpass(noise(0.3), 1200, 1.5), 0.09, 14), 0.5, 0.03),
                              (env(highpass(noise(0.015), 2500), 0.001, 200), 0.4, 0)), 0.7)


def zombies():
    for i in range(3):
        thud = env(tone(150 - 20 * i, 0.09), 0.001, 55)
        squish = env(lowpass(noise(0.09), 1100 + 250 * i), 0.002, 45)
        save("zombie_hit%d" % (i + 1), mix((thud, 0.8, 0), (squish, 0.9, 0)), 0.6)

    for i, base in enumerate((105, 88, 125)):
        cry = shape(voice(lambda t, b=base: b * (1.15 - 1.1 * t), [(520, 6, 1.0), (980, 8, 0.6)], 0.34, 0.2), 0.02, 0.18)
        fall = env(tone(lambda t: 95 * math.exp(-t * 3), 0.25), 0.003, 15)
        squelch = env(lowpass(noise(0.3), lambda t: 1000 * math.exp(-t * 10) + 120), 0.004, 14)
        save("zombie_death%d" % (i + 1), mix((cry, 1.0, 0), (fall, 0.8, 0.12), (squelch, 0.55, 0.12)), 0.7)

    groans = [
        (lambda t: 82 + 12 * math.sin(t * 5), [(450, 5, 1.0), (820, 7, 0.7)], 0.95),
        (lambda t: 98 - 18 * t, [(700, 6, 1.0), (1150, 8, 0.6)], 0.75),
        (lambda t: 70 + 25 * t, [(330, 5, 1.0), (700, 6, 0.6), (2300, 9, 0.1)], 1.1),
        (lambda t: 112 + 20 * math.sin(t * 9), [(600, 7, 1.0), (1000, 8, 0.7)], 0.6),
    ]
    for i, (pitch, formants, length) in enumerate(groans):
        save("zombie_groan%d" % (i + 1), reverb(shape(voice(pitch, formants, length, 0.16), 0.18, 0.3), 0.2, 0.2), 0.6)

    save("big_step", mix((env(tone(lambda t: 74 * math.exp(-t * 4), 0.24), 0.003, 16), 1.0, 0),
                         (env(lowpass(noise(0.2), 420), 0.004, 22), 0.8, 0)), 0.75)

    pops = [(env(tone(lambda t, f=rng.uniform(180, 520): f * (1 + 5 * t), 0.05), 0.002, 60), 0.5, rng.uniform(0.02, 0.35)) for _ in range(12)]
    save("bloater_burst", reverb(mix((env(lowpass(noise(0.45), lambda t: 2200 * math.exp(-t * 8) + 200), 0.003, 8), 1.0, 0),
                                     (env(tone(lambda t: 110 * math.exp(-t * 5), 0.35), 0.002, 11), 0.8, 0), *pops), 0.15, 0.2), 0.8)

    shriek = voice(lambda t: 640 + 520 * math.sin(math.pi * min(1.0, t / 0.8)) + 45 * math.sin(t * 60),
                   [(1500, 5, 1.0), (2700, 7, 0.8), (3600, 8, 0.4)], 0.85, 0.08, 0.25)
    save("scream", reverb(shape(shriek, 0.05, 0.28), 0.45, 0.45, 1.8), 0.75)

    roar = voice(lambda t: 62 - 12 * t + 5 * math.sin(t * 17), [(310, 3, 1.0), (680, 4, 0.8), (1400, 6, 0.25)], 1.5, 0.3, 0.3)
    rumble = shape(lowpass(noise(1.5), 220), 0.2, 0.6)
    save("boss_roar", reverb(drive(mix((shape(roar, 0.12, 0.55), 2.4, 0), (rumble, 1.0, 0)), 1.8), 0.4, 0.6, 2.0), 0.9)

    summon = voice(lambda t: 55 + 60 * t, [(400, 4, 1.0), (900, 6, 0.5)], 0.8, 0.25)
    whoosh = shape(bandpass(noise(0.9), 500, 1.2), 0.5, 0.2)
    save("boss_summon", reverb(mix((shape(summon, 0.2, 0.2), 1.2, 0), (whoosh, 1.0, 0), (env(tone(48, 0.7), 0.05, 5), 0.8, 0.2)),
                               0.35, 0.4, 1.6), 0.8)

    dying = voice(lambda t: 95 * math.exp(-t * 0.75), [(350, 3, 1.0), (750, 4, 0.7)], 1.9, 0.3, 0.35)
    save("boss_death", reverb(drive(mix((shape(dying, 0.05, 0.9), 2.2, 0), (env(lowpass(noise(1.4), 500), 0.02, 2.6), 1.0, 0.55),
                                        (env(tone(lambda t: 55 * math.exp(-t), 1.4), 0.02, 2.4), 1.0, 0.55)), 1.6), 0.4, 0.6, 2.0), 0.9)


def abilities():
    save("aim_start", mix((env(highpass(noise(0.03), 1800), 0.001, 120), 0.8, 0), (env(highpass(noise(0.03), 1200), 0.001, 100), 0.9, 0.09),
                          (env(tone(lambda t: 420 + 1400 * t, 0.22, "tri"), 0.02, 9), 0.5, 0.1)), 0.65)

    beat = env(tone(lambda t: 90 * math.exp(-t * 9) + 40, 0.16), 0.003, 24)
    rise = shape(lowpass(tone(lambda t: 180 + 900 * t * t, 0.75, "saw"), 2400), 0.2, 0.15)
    save("adrenaline", reverb(mix((beat, 1.0, 0), (beat, 0.8, 0.17), (beat, 1.0, 0.42), (beat, 0.8, 0.57), (rise, 0.3, 0.1)), 0.2, 0.3), 0.8)

    drum = mix((env(tone(lambda t: 120 * math.exp(-t * 6) + 40, 0.35), 0.002, 11), 1.0, 0), (env(lowpass(noise(0.2), 1200), 0.002, 22), 0.5, 0))
    save("rally", reverb(mix((drum, 1.0, 0), (drum, 0.7, 0.16), (drum, 1.0, 0.32),
                             (brass(392, 0.16), 0.55, 0.0), (brass(523, 0.16), 0.55, 0.16),
                             (brass(659, 0.7), 0.55, 0.32), (brass(523, 0.7), 0.4, 0.32), (brass(392, 0.7), 0.35, 0.32)),
                         0.3, 0.4), 0.85)

    warble = tone(lambda t: (900 - 560 * t) * (1 + 0.13 * math.sin(TAU * 16 * t)), 0.5, "tri")
    save("stun", reverb(env(warble, 0.01, 5), 0.3, 0.3), 0.55)
    save("ability_ready", reverb(notes([880, 1319], 0.09, 0.3, "sine", 10), 0.25, 0.3), 0.45)


def events():
    for i in range(2):
        crack = env(highpass(lowpass(noise(0.18), 3200), 400), 0.001, 30 + 8 * i)
        thud = env(tone(lambda t: 100 * math.exp(-t * 5), 0.38), 0.002, 11)
        stone = env(lowpass(noise(0.35), 700), 0.004, 14)
        save("gate_hit%d" % (i + 1), reverb(mix((crack, 0.8, 0), (thud, 1.0, 0), (stone, 0.8, 0.01)), 0.18, 0.25), 0.8)

    crashes = []
    for k in range(16):
        at = rng.uniform(0.0, 1.5)
        hit = mix((env(tone(rng.uniform(45, 110), 0.3), 0.002, 13), 1.0, 0), (env(lowpass(noise(0.3), rng.uniform(500, 2500)), 0.002, 16), 0.9, 0))
        crashes.append((hit, 1.0 - at * 0.4, at))
    save("gate_collapse", reverb(drive(mix(*crashes, (shape(lowpass(noise(2.2), 260), 0.1, 1.2), 1.6, 0)), 1.2), 0.35, 0.6, 1.8), 0.9)

    save("wave_start", reverb(mix((brass(220, 0.34), 0.9, 0), (brass(330, 0.75), 0.9, 0.3), (brass(220, 0.75), 0.5, 0.3)), 0.35, 0.45, 1.5), 0.7)

    drum = mix((env(tone(lambda t: 85 * math.exp(-t * 4) + 30, 0.6), 0.003, 6), 1.0, 0), (env(lowpass(noise(0.3), 600), 0.003, 14), 0.6, 0))
    save("boss_wave", reverb(mix((drum, 1.3, 0), (drum, 1.0, 0.45), (drum, 1.3, 0.9),
                                 (brass(110, 0.85, 1100), 0.8, 0.0), (brass(104, 1.1, 1100), 0.9, 0.9), (brass(156, 1.1, 900), 0.45, 0.9)),
                             0.4, 0.6, 1.8), 0.85)

    save("wave_clear", reverb(notes([659, 831, 988, 1319], 0.075, 0.35, "sine", 8), 0.3, 0.35), 0.55)

    sweep = shape(bandpass(noise(1.4), 700, 0.8), 0.7, 0.5)
    save("map_travel", reverb(mix((sweep, 1.2, 0), (notes([262, 392, 523, 784], 0.13, 0.9, "tri", 3, 2200), 0.5, 0.35)), 0.35, 0.5, 1.6), 0.7)

    fanfare = [(523, 0.0, 0.2), (523, 0.2, 0.2), (523, 0.4, 0.2), (698, 0.6, 0.55), (622, 1.15, 0.25), (698, 1.4, 1.1)]
    layers = [(brass(f, d), 0.6, at) for f, at, d in fanfare]
    layers += [(brass(f * 1.26, d), 0.35, at) for f, at, d in fanfare] + [(brass(f * 0.75, d), 0.3, at) for f, at, d in fanfare]
    layers.append((bell([1397, 2093, 2794], 1.2, 3), 0.25, 1.4))
    save("victory", reverb(mix(*layers), 0.35, 0.6, 1.6), 0.8)

    dirge = [(392, 0.0, 0.45), (370, 0.45, 0.45), (349, 0.9, 0.45), (262, 1.35, 1.3)]
    layers = [(brass(f * 0.5, d, 900), 0.8, at) for f, at, d in dirge] + [(brass(f * 0.595, d, 900), 0.4, at) for f, at, d in dirge]
    layers.append((env(tone(55, 1.8), 0.1, 2), 0.6, 1.35))
    save("defeat", reverb(mix(*layers), 0.4, 0.7, 2.0), 0.8)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for name in os.listdir(OUT_DIR):
        if name.endswith(".wav"):
            os.remove(os.path.join(OUT_DIR, name))
    interface()
    economy()
    guns()
    explosions()
    zombies()
    abilities()
    events()
    print("Wrote %d sounds to %s" % (len(os.listdir(OUT_DIR)), os.path.normpath(OUT_DIR)))


if __name__ == "__main__":
    main()
