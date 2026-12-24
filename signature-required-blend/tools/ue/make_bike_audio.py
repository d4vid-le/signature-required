#!/usr/bin/env python3
"""Generate the bike FX audio sources as 48 kHz mono WAVs (pure stdlib).

Sound design (softer, realistic rubber/mechanical layers, no pure-tone squeals or sharp clicks):

  SW_TireScrub.wav   looping rear-tyre scrub: broad rubbery band noise (~600-2600 Hz) with a
                     granular flutter and a low 60-170 Hz rumble swell. No tone, no hiss above 3 kHz.
  SW_Wind.wav        looping low wind bed (40-300 Hz with a soft 350-800 Hz air layer).
  SW_ChainWhir.wav   looping chain/pedal whirr, exactly one 0.792 s pedal revolution (= Ride_Pedal clip):
                     soft band noise + three low-passed tick thumps + faint low rumble.
  SW_SkidChirp.wav   one-shot lock-up catch: soft low "thup" (~95/150 Hz) + a short band-limited
                     scrub burst, ~0.26 s, no descending squeal.
  SW_ExitWhoosh.wav  one-shot slingshot whoosh: falling-cutoff low band noise swell, ~0.55 s.

Loops are periodic over their length: filters are run circularly (the noise is wrapped through the
filter over several periods, steady state) and all LFOs complete whole cycles.
Run: python3 make_bike_audio.py
"""
import math
import os
import random
import struct
import wave

SR = 48000
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "audio_src")
TAU = 2.0 * math.pi


def write_wav(name, samples, peak=0.6):
    os.makedirs(OUT_DIR, exist_ok=True)
    m = max(1e-9, max(abs(s) for s in samples))
    scale = peak / m
    path = os.path.join(OUT_DIR, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        frames = bytearray()
        for s in samples:
            v = int(max(-1.0, min(1.0, s * scale)) * 32767.0)
            frames += struct.pack("<h", v)
        w.writeframes(frames)
    rms = math.sqrt(sum(v * v for v in samples) / max(1, len(samples))) * scale
    zc = sum(1 for i in range(1, len(samples)) if (samples[i - 1] < 0) != (samples[i] < 0)) / (len(samples) / SR) / 2.0
    print("wrote %-22s %.2fs  peak=%.2f rms=%.3f  zcr~%.0f Hz" % (name, len(samples) / SR, peak, rms, zc))


# --------------------------------------------------------------------------- DSP helpers

def biquad_coeffs(kind, fc, q=0.707):
    """RBJ cookbook biquad (lowpass / highpass / bandpass with 0 dB peak gain)."""
    w0 = TAU * fc / SR
    cosw, sinw = math.cos(w0), math.sin(w0)
    alpha = sinw / (2.0 * q)
    if kind == "lp":
        b0 = (1.0 - cosw) * 0.5
        b1 = 1.0 - cosw
        b2 = (1.0 - cosw) * 0.5
        a0 = 1.0 + alpha
        a1 = -2.0 * cosw
        a2 = 1.0 - alpha
    elif kind == "hp":
        b0 = (1.0 + cosw) * 0.5
        b1 = -(1.0 + cosw)
        b2 = (1.0 + cosw) * 0.5
        a0 = 1.0 + alpha
        a1 = -2.0 * cosw
        a2 = 1.0 - alpha
    elif kind == "bp":
        b0 = alpha
        b1 = 0.0
        b2 = -alpha
        a0 = 1.0 + alpha
        a1 = -2.0 * cosw
        a2 = 1.0 - alpha
    else:
        raise ValueError(kind)
    return (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)


def biquad_run(x, coeffs):
    """Transposed direct form II biquad over a signal (zero initial state, non-circular)."""
    b0, b1, b2, a1, a2 = coeffs
    z1 = 0.0
    z2 = 0.0
    y = [0.0] * len(x)
    for i, xi in enumerate(x):
        yi = b0 * xi + z1
        z1 = b1 * xi - a1 * yi + z2
        z2 = b2 * xi - a2 * yi
        y[i] = yi
    return y


def biquad_circ(x, coeffs, loops=4):
    """Biquad over a periodic signal: run several periods so the state wraps into steady state."""
    n = len(x)
    b0, b1, b2, a1, a2 = coeffs
    z1 = 0.0
    z2 = 0.0
    y = [0.0] * n
    for _ in range(loops):
        for i in range(n):
            xi = x[i]
            yi = b0 * xi + z1
            z1 = b1 * xi - a1 * yi + z2
            z2 = b2 * xi - a2 * yi
            y[i] = yi
    return y


def chain_circ(x, coeffs_list):
    y = x
    for c in coeffs_list:
        y = biquad_circ(y, c)
    return y


def rms_norm(x, target, n):
    s = sum(v * v for v in x) / max(1, n)
    k = target / max(1e-9, math.sqrt(s))
    return [v * k for v in x]


def noise(n, seed):
    rnd = random.Random(seed)
    return [rnd.uniform(-1.0, 1.0) for _ in range(n)]


# --------------------------------------------------------------------------- sounds

def make_tire_scrub():
    """Soft rubbery scrub loop (2.2 s): band noise + granular flutter + low rumble, no tone."""
    dur = 2.2
    n = int(SR * dur)

    # body: broad bandpass around 700 Hz, rolled off above ~2.6 kHz so it reads as rubber, not hiss
    body = chain_circ(noise(n, 101), [biquad_coeffs("bp", 680.0, 0.55), biquad_coeffs("lp", 2500.0, 0.7)])
    # a little airy texture on top at low level (band 1200-3200, well under the body)
    air = chain_circ(noise(n, 202), [biquad_coeffs("bp", 1700.0, 0.8), biquad_coeffs("lp", 3200.0, 0.7)])
    # low rubber rumble 55..170 Hz
    rumble = chain_circ(noise(n, 303), [biquad_coeffs("lp", 190.0, 0.7), biquad_coeffs("hp", 52.0, 0.7)])
    # slow grain: low-passed noise modulates the body amplitude (surface grit, ~30 Hz, smooth)
    grain = biquad_circ(noise(n, 404), biquad_coeffs("lp", 30.0, 0.7))

    body = rms_norm(body, 1.0, n)
    air = rms_norm(air, 0.20, n)
    rumble = rms_norm(rumble, 0.42, n)
    grain = rms_norm(grain, 1.0, n)

    out = []
    for i in range(n):
        u = i / n
        slow = 0.88 + 0.08 * math.sin(TAU * 2 * u + 0.4) + 0.04 * math.sin(TAU * 5 * u + 1.7)
        g = max(0.55, min(1.25, 0.92 + 0.30 * grain[i]))
        s = (body[i] * 0.82 * g + air[i] * g + rumble[i] * 0.55 * (0.85 + 0.15 * math.sin(TAU * 3 * u + 0.9))) * slow
        out.append(s)
    write_wav("SW_TireScrub.wav", out, peak=0.46)


def make_wind():
    """Low wind bed (3 s loop): soft low rumble + faint airy band."""
    dur = 3.0
    n = int(SR * dur)
    low = chain_circ(noise(n, 777), [biquad_coeffs("lp", 260.0, 0.7), biquad_coeffs("hp", 38.0, 0.7)])
    air = chain_circ(noise(n, 778), [biquad_coeffs("bp", 520.0, 0.8), biquad_coeffs("lp", 1100.0, 0.7)])
    low = rms_norm(low, 1.0, n)
    air = rms_norm(air, 0.22, n)
    out = []
    for i in range(n):
        u = i / n
        swell = 0.82 + 0.12 * math.sin(TAU * 2 * u + 0.3) + 0.06 * math.sin(TAU * 3 * u + 2.2)
        gust = 0.93 + 0.07 * math.sin(TAU * 5 * u + 1.0)
        out.append((low[i] * 0.9 + air[i]) * swell * gust)
    write_wav("SW_Wind.wav", out, peak=0.42)


def make_chain_whir():
    """One pedal revolution (0.792 s): soft whirr + three low-passed tick thumps + faint rumble."""
    dur = 0.792
    n = int(round(SR * dur))
    whirr = chain_circ(noise(n, 31415), [biquad_coeffs("bp", 820.0, 0.75), biquad_coeffs("lp", 2600.0, 0.7)])
    low = chain_circ(noise(n, 31416), [biquad_coeffs("lp", 170.0, 0.7), biquad_coeffs("hp", 55.0, 0.7)])
    whirr = rms_norm(whirr, 0.85, n)
    low = rms_norm(low, 0.30, n)
    # click envelope: soft low-passed band-limited thump (no 2 kHz sine ping)
    rnd = random.Random(27182)
    clicks = [0.02 + k * dur / 3.0 for k in range(3)]
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        s = (whirr[i] + low[i]) * (0.90 + 0.10 * math.sin(TAU * u + 0.3))
        for t0 in clicks:
            dt = t - t0
            if 0.0 <= dt < 0.055:
                env = min(1.0, dt / 0.004) * math.exp(-dt / 0.016)
                tick = (0.55 * math.sin(TAU * 380.0 * dt) + 0.25 * math.sin(TAU * 640.0 * dt)) * 0.5
                tick += 0.35 * rnd.uniform(-1.0, 1.0) * math.exp(-dt / 0.006)
                s += 0.38 * env * tick
        out.append(s)
    write_wav("SW_ChainWhir.wav", out, peak=0.40)


def make_skid_chirp():
    """Lock-up catch one-shot (0.26 s): soft low thup + short band-limited scrub burst."""
    dur = 0.26
    n = int(SR * dur)
    burst = biquad_run(noise(n, 2718), biquad_coeffs("bp", 700.0, 0.6))
    burst = biquad_run(burst, biquad_coeffs("lp", 2200.0, 0.7))
    air = biquad_run(noise(n, 2719), biquad_coeffs("bp", 1300.0, 0.8))
    m = max(1e-9, max(abs(v) for v in burst))
    burst = [v / m for v in burst]
    m2 = max(1e-9, max(abs(v) for v in air))
    air = [v / m2 for v in air]
    out = []
    for i in range(n):
        t = i / SR
        # rubber catch envelope: 12 ms soft attack, ~70 ms decay
        env = min(1.0, t / 0.012) * math.exp(-max(0.0, t - 0.012) / 0.070)
        # low "thup": 95 Hz + 150 Hz, soft 45 ms decay
        thup = (0.62 * math.sin(TAU * 95.0 * t) + 0.38 * math.sin(TAU * 150.0 * t)) * math.exp(-t / 0.045) * min(1.0, t / 0.006)
        s = (0.62 * burst[i] + 0.26 * air[i]) * env * 0.75 + thup * 0.42
        out.append(s)
    # smooth tail to true zero
    fade = int(SR * 0.02)
    for i in range(fade):
        out[-1 - i] *= i / fade
    write_wav("SW_SkidChirp.wav", out, peak=0.55)


def make_exit_whoosh():
    """Slingshot whoosh one-shot (0.55 s): soft falling-cutoff lower band noise swell."""
    dur = 0.55
    n = int(SR * dur)
    rnd = random.Random(1618)
    lp = 0.0
    air = 0.0
    a_air = 1.0 - math.exp(-TAU * 1500.0 / SR)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        env = (math.sin(math.pi * min(1.0, u ** 0.8)) ** 1.6) * ((1.0 - u) ** 0.4)
        fc = 900.0 * (1.0 - 0.72 * u) + 160.0
        a = 1.0 - math.exp(-TAU * fc / SR)
        w = rnd.uniform(-1.0, 1.0)
        lp += a * (w - lp)
        air += a_air * (w - air)
        s = (0.95 * lp + 0.14 * (air - lp)) * env
        out.append(s)
    write_wav("SW_ExitWhoosh.wav", out, peak=0.42)


if __name__ == "__main__":
    make_tire_scrub()
    make_wind()
    make_chain_whir()
    make_skid_chirp()
    make_exit_whoosh()
