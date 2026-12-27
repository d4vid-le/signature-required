#!/usr/bin/env python3
"""Generate the bike FX audio sources as 48 kHz mono WAVs (pure stdlib).

Sound design (tactile rubber / mechanical layers, no harsh pure-tone squeals or clicks):

  SW_TireScrub.wav   looping rear-tyre scrub (2.4 s): broad rubbery noise, two narrow resonant
                     "bite" bands that give the locked tyre a soft singing quality, slow grain and
                     a low 55-160 Hz rumble (kept modest so the music owns the sub-bass).
  SW_Wind.wav        looping speed wind bed (4.0 s): deep rush (65-210 Hz), moving air (350-900 Hz),
                     airy top (0.9-2.2 kHz) and a whisper of hiss, with slow whole-cycle gusts.
  SW_ChainWhir.wav   looping fixed-gear drivetrain whirr, exactly one 0.792 s pedal revolution
                     (= Ride_Pedal clip): fine roller whirr with 49-tooth AM, body, low hum and
                     three soft engagement pulses (not clicks).
  SW_SkidChirp.wav   one-shot lock-up catch (~0.30 s): low rubber "thup" plus a short, band-limited
                     resonant scrub chirp and chatter, no falling sine squeal.
  SW_ExitWhoosh.wav  one-shot slingshot whoosh (~0.62 s): band-pass noise with a rising-then-falling
                     cutoff sweep and a sharp release peak, like a burst of acceleration.
  SW_CanClank.wav    one-shot aluminium can strike (~0.42 s): inharmonic modal ring, bright 6 ms
                     noise transient and a short airy "psst" tail.
  SW_TireThump.wav   one-shot curb / pothole / hop-landing thump (~0.30 s): short pitch-dropping
                     low thump, mid tyre knock and a little surface rattle.
  SW_ImpactThud.wav  one-shot hard body impact (~0.62 s): deep pitch-dropping sub punch, body whump,
                     crack and metallic rattle for walls and traffic clips.
  SW_HaloChime.wav   one-shot golden halo reward (~0.95 s): rising A-flat major bell arpeggio
                     (matches the key of the city theme "The Chase") with soft shimmer and tail.
  SW_Siren.wav       looping police cruiser two-tone wail (1.2 s): 760 <-> 980 Hz glide with a
                     smoothed square modulation (period 0.6 s, mean 870 Hz = exactly 1044 cycles),
                     two slightly detuned voices and 6 Hz motor tremolo; phase-continuous loop.

Loops are periodic over their length: filters are run circularly (the noise is wrapped through the
filter for several periods, steady state) and all LFOs complete whole cycles.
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


def write_wav(name, samples, peak=0.6, loop=False):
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
    extra = ""
    if loop:
        # Seam health: the jump from the last sample back to the first should be tiny.
        scaled = [s * scale for s in samples]
        seam = abs(scaled[0] - scaled[-1])
        typ = math.sqrt(sum((scaled[i] - scaled[i - 1]) ** 2 for i in range(1, len(scaled))) / max(1, len(scaled) - 1))
        extra = "  seam=%.4f (step rms %.4f)" % (seam, typ)
    print("wrote %-22s %.2fs  peak=%.2f rms=%.3f  zcr~%.0f Hz%s" % (name, len(samples) / SR, peak, rms, zc, extra))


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
    elif kind == "notch":
        b0 = 1.0
        b1 = -2.0 * cosw
        b2 = 1.0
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


def chain_run(x, coeffs_list):
    y = x
    for c in coeffs_list:
        y = biquad_run(y, c)
    return y


def rms_norm(x, target, n=None):
    n = len(x) if n is None else n
    s = sum(v * v for v in x) / max(1, n)
    k = target / max(1e-9, math.sqrt(s))
    return [v * k for v in x]


def peak_norm(x, target=1.0):
    m = max(1e-9, max(abs(v) for v in x))
    return [v * (target / m) for v in x]


def noise(n, seed):
    rnd = random.Random(seed)
    return [rnd.uniform(-1.0, 1.0) for _ in range(n)]


def smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def fade_tail(x, seconds=0.02):
    n = len(x)
    fade = min(n, int(SR * seconds))
    for i in range(fade):
        x[-1 - i] *= i / fade
    return x


def svf_bandpass(x, fc_fn, q=1.0):
    """Chamberlin state-variable band-pass with a time-varying cutoff. Stable for fc << SR/6."""
    low = 0.0
    band = 0.0
    damp = 1.0 / q
    out = [0.0] * len(x)
    n = len(x)
    for i, xi in enumerate(x):
        fc = max(30.0, min(6000.0, fc_fn(i / max(1, n - 1))))
        f = 2.0 * math.sin(math.pi * fc / SR)
        low += f * band
        high = xi - low - damp * band
        band += f * high
        out[i] = band
    return out


# --------------------------------------------------------------------------- continuous beds

def make_tire_scrub():
    """Rubbery locked-wheel scrub loop (2.4 s), with a soft resonant 'bite' and low rumble."""
    dur = 2.4
    n = int(SR * dur)

    body = chain_circ(noise(n, 101), [biquad_coeffs("bp", 620.0, 0.55), biquad_coeffs("hp", 220.0, 0.7), biquad_coeffs("lp", 2600.0, 0.7)])
    # narrow bands: heat/singing quality of rubber dragging on asphalt, modulated by surface grain
    sing1 = chain_circ(noise(n, 111), [biquad_coeffs("bp", 980.0, 5.5), biquad_coeffs("lp", 3200.0, 0.7)])
    sing2 = chain_circ(noise(n, 122), [biquad_coeffs("bp", 1560.0, 4.5), biquad_coeffs("lp", 3200.0, 0.7)])
    air = chain_circ(noise(n, 202), [biquad_coeffs("bp", 3300.0, 0.7), biquad_coeffs("lp", 4800.0, 0.7)])
    rumble = chain_circ(noise(n, 303), [biquad_coeffs("lp", 170.0, 0.7), biquad_coeffs("hp", 55.0, 0.7)])
    grain = rms_norm(biquad_circ(noise(n, 404), biquad_coeffs("lp", 28.0, 0.7)), 1.0, n)

    body = rms_norm(body, 1.0, n)
    sing1 = rms_norm(sing1, 1.0, n)
    sing2 = rms_norm(sing2, 1.0, n)
    air = rms_norm(air, 1.0, n)
    rumble = rms_norm(rumble, 1.0, n)

    out = []
    for i in range(n):
        u = i / n
        slow = 0.90 + 0.06 * math.sin(TAU * u + 0.4) + 0.04 * math.sin(TAU * 3 * u + 1.7)
        g = max(0.50, min(1.35, 0.94 + 0.26 * grain[i]))
        s = body[i] * 0.86 * (0.86 + 0.16 * g)
        # the two resonant bands trade a little energy as the contact patch shudders
        s += (sing1[i] * 0.17 + sing2[i] * 0.115) * (0.72 + 0.28 * g) * (0.86 + 0.14 * math.sin(TAU * 5 * u + 0.9))
        s += air[i] * 0.095 * (0.8 + 0.2 * math.sin(TAU * 7 * u + 1.2))
        s += rumble[i] * 0.22 * (0.82 + 0.18 * math.sin(TAU * 2 * u + 0.7))
        out.append(s * slow)
    write_wav("SW_TireScrub.wav", out, peak=0.46, loop=True)


def make_wind():
    """Layered speed-wind bed (4 s loop), high-passed to leave the music's sub-bass clear."""
    dur = 4.0
    n = int(SR * dur)
    low = chain_circ(noise(n, 777), [biquad_coeffs("hp", 65.0, 0.7), biquad_coeffs("lp", 210.0, 0.65)])
    mid = chain_circ(noise(n, 778), [biquad_coeffs("bp", 390.0, 0.6), biquad_coeffs("lp", 950.0, 0.7)])
    air = chain_circ(noise(n, 779), [biquad_coeffs("bp", 900.0, 0.6), biquad_coeffs("lp", 2200.0, 0.7)])
    hiss = chain_circ(noise(n, 780), [biquad_coeffs("bp", 2600.0, 0.7), biquad_coeffs("lp", 5200.0, 0.7)])

    low = rms_norm(low, 1.0, n)
    mid = rms_norm(mid, 1.0, n)
    air = rms_norm(air, 1.0, n)
    hiss = rms_norm(hiss, 1.0, n)

    out = []
    for i in range(n):
        u = i / n
        slow = 0.78 + 0.12 * math.sin(TAU * 2 * u + 0.2) + 0.07 * math.sin(TAU * 3 * u + 1.7) + 0.03 * math.sin(TAU * 5 * u + 0.4)
        gust = 0.94 + 0.06 * math.sin(TAU * 7 * u + 0.9)
        s = low[i] * 0.86
        s += mid[i] * 0.44 * (0.88 + 0.12 * math.sin(TAU * 5 * u + 2.1))
        s += air[i] * 0.28 * (0.84 + 0.16 * math.sin(TAU * 7 * u + 0.3))
        s += hiss[i] * 0.075 * (0.78 + 0.22 * math.sin(TAU * 9 * u + 1.1))
        out.append(s * slow * gust)
    write_wav("SW_Wind.wav", out, peak=0.42, loop=True)


def make_chain_whir():
    """One fixed-gear pedal revolution (0.792 s): roller whirr, low hum, three soft pulses."""
    dur = 0.792
    n = int(round(SR * dur))
    fine = chain_circ(noise(n, 31415), [biquad_coeffs("bp", 1750.0, 1.25), biquad_coeffs("hp", 1100.0, 0.7), biquad_coeffs("lp", 3800.0, 0.7)])
    body = chain_circ(noise(n, 31413), [biquad_coeffs("bp", 900.0, 0.9), biquad_coeffs("lp", 2100.0, 0.7)])
    low = chain_circ(noise(n, 31416), [biquad_coeffs("hp", 70.0, 0.7), biquad_coeffs("lp", 260.0, 0.7)])

    fine = rms_norm(fine, 1.0, n)
    body = rms_norm(body, 1.0, n)
    low = rms_norm(low, 1.0, n)

    # three soft drivetrain engagement pulses per crank turn (felt as texture, not a broken tick)
    pulse_centers = [0.10, 0.10 + 1.0 / 3.0, 0.10 + 2.0 / 3.0]
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        # 49 teeth per chainring revolution -> 49 AM cycles per loop, periodic and cadence-locked
        s = fine[i] * 0.72 * (0.86 + 0.14 * math.sin(TAU * 49.0 * u + 0.3))
        s += body[i] * 0.46 * (0.86 + 0.14 * math.sin(TAU * 4.0 * u + 1.0))
        s += low[i] * 0.22 * (0.90 + 0.10 * math.sin(TAU * 2.0 * u + 0.5))
        pulse = 0.0
        for c in pulse_centers:
            dt = u - c
            # wrap the gaussian so the pulse centred just below 1.0 would still be periodic
            if dt > 0.5:
                dt -= 1.0
            if dt < -0.5:
                dt += 1.0
            env = math.exp(-((dt * dur) / 0.010) ** 2)
            pulse += env * (0.55 * math.sin(TAU * 310.0 * (dt * dur)) + 0.25 * math.sin(TAU * 520.0 * (dt * dur)))
        s += pulse * 0.060
        out.append(s)
    write_wav("SW_ChainWhir.wav", out, peak=0.36, loop=True)


# --------------------------------------------------------------------------- one-shots

def make_skid_chirp():
    """Lock-up catch one-shot (~0.30 s): soft rubber thup + short resonant scrub chirp."""
    dur = 0.30
    n = int(SR * dur)
    res1 = rms_norm(chain_run(noise(n, 2718), [biquad_coeffs("bp", 940.0, 6.0)]), 1.0, n)
    res2 = rms_norm(chain_run(noise(n, 2719), [biquad_coeffs("bp", 1500.0, 4.5)]), 1.0, n)
    air = rms_norm(chain_run(noise(n, 2720), [biquad_coeffs("bp", 2700.0, 0.9)]), 1.0, n)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        # resonant rubber scrub envelope: quick catch, ~70 ms ring, gentle chatter
        env = min(1.0, t / 0.006) * math.exp(-max(0.0, t - 0.006) / 0.070)
        chat = 0.78 + 0.22 * math.sin(TAU * 46.0 * t)
        # soft frequency fall on the friction tone (not a long sine squeal)
        f = 1010.0 - 140.0 * smoothstep(0.0, 0.14, t)
        phase += TAU * f * (1.0 + 0.018 * math.sin(TAU * 37.0 * t)) / SR
        tone = math.sin(phase) * 0.12
        s = (res1[i] * 0.52 + res2[i] * 0.31 + tone + air[i] * 0.10) * env * chat
        # low rubber "thup": 92 + 148 Hz, ~40 ms decay
        thup = (0.68 * math.sin(TAU * 92.0 * t) + 0.32 * math.sin(TAU * 148.0 * t)) * math.exp(-t / 0.040) * min(1.0, t / 0.004)
        s += thup * 0.46
        out.append(s)
    fade_tail(out, 0.025)
    write_wav("SW_SkidChirp.wav", out, peak=0.52)


def make_exit_whoosh():
    """Slingshot whoosh (~0.62 s): band-pass rising-then-falling sweep with a release peak."""
    dur = 0.62
    n = int(SR * dur)
    w = noise(n, 1618)
    peak_u = 0.36
    def cutoff(u):
        if u < peak_u:
            return 300.0 + 1500.0 * (u / peak_u) ** 1.7
        v = (u - peak_u) / (1.0 - peak_u)
        return 1800.0 - 1250.0 * (v ** 1.2)
    bp = rms_norm(svf_bandpass(w, cutoff, q=1.15), 1.0, n)
    lp = rms_norm(chain_run(w, [biquad_coeffs("lp", 420.0, 0.7), biquad_coeffs("hp", 110.0, 0.7)]), 1.0, n)
    air = rms_norm(chain_run(noise(n, 1619), [biquad_coeffs("bp", 3400.0, 0.8)]), 1.0, n)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        rise = smoothstep(0.0, peak_u, u) ** 1.6
        if u >= peak_u:
            fall = math.exp(-(u - peak_u) / 0.24)
        else:
            fall = 1.0
        env = rise * fall
        air_env = smoothstep(0.02, 0.28, u) * math.exp(-max(0.0, u - 0.28) / 0.16)
        s = bp[i] * 0.95 + lp[i] * 0.28 * env + air[i] * 0.075 * air_env
        out.append(s * env)
    # roll the top off so the sweep reads as moving air, not hiss
    out = chain_run(out, [biquad_coeffs("lp", 4200.0, 0.7), biquad_coeffs("hp", 120.0, 0.7)])
    fade_tail(out, 0.035)
    write_wav("SW_ExitWhoosh.wav", out, peak=0.42)


def make_can_clank():
    """Aluminium can strike (~0.42 s): inharmonic modal ring + noise transient + airy tail."""
    dur = 0.42
    n = int(SR * dur)
    rnd = random.Random(5150)
    # modal ring: (Hz, amplitude, decay seconds)
    modes = [
        (660.0, 0.20, 0.055),
        (965.0, 0.16, 0.045),
        (1480.0, 0.28, 0.060),
        (2140.0, 0.42, 0.050),
        (2875.0, 0.34, 0.038),
        (3780.0, 0.26, 0.030),
        (5060.0, 0.18, 0.022),
        (6640.0, 0.10, 0.014),
    ]
    # bright, very short noise transient (the "tick" of the strike)
    transient = rms_norm(chain_run(noise(n, 5151), [biquad_coeffs("bp", 2700.0, 0.7)]), 1.0, n)
    psst = rms_norm(chain_run(noise(n, 5152), [biquad_coeffs("bp", 3900.0, 0.55), biquad_coeffs("lp", 6500.0, 0.7)]), 1.0, n)
    thock = rms_norm(chain_run(noise(n, 5153), [biquad_coeffs("bp", 310.0, 1.1)]), 1.0, n)
    phases = [rnd.uniform(0.0, TAU) for _ in modes]
    out = []
    for i in range(n):
        t = i / SR
        att = 1.0 - math.exp(-t / 0.0007)
        s = 0.0
        for (f, a, dec), ph in zip(modes, phases):
            # slightly detuned twin makes the ring feel like a hollow cylinder, not a pure sine
            s += a * att * math.exp(-t / dec) * (0.62 * math.sin(TAU * f * t + ph) + 0.38 * math.sin(TAU * f * 1.006 * t + ph * 0.7))
        s *= 0.58
        s += transient[i] * 0.58 * math.exp(-t / 0.0045) * att
        s += psst[i] * 0.10 * min(1.0, t / 0.004) * math.exp(-t / 0.050)
        s += thock[i] * 0.34 * min(1.0, t / 0.0015) * math.exp(-t / 0.020)
        out.append(s)
    out = chain_run(out, [biquad_coeffs("hp", 150.0, 0.7)])
    fade_tail(out, 0.04)
    write_wav("SW_CanClank.wav", out, peak=0.55)


def make_tire_thump():
    """Curb / pothole / landing thump (~0.30 s): low pitch-drop thump + tyre knock + rattle."""
    dur = 0.30
    n = int(SR * dur)
    knock = rms_norm(chain_run(noise(n, 6161), [biquad_coeffs("bp", 300.0, 1.1)]), 1.0, n)
    slap = rms_norm(chain_run(noise(n, 6162), [biquad_coeffs("bp", 1400.0, 0.7), biquad_coeffs("lp", 3200.0, 0.7)]), 1.0, n)
    rattle = rms_norm(chain_run(noise(n, 6163), [biquad_coeffs("bp", 3200.0, 0.9)]), 1.0, n)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        # 62 Hz settling thump with a short pitch drop from ~112 Hz
        f = 62.0 + 50.0 * math.exp(-t / 0.022)
        phase += TAU * f / SR
        att = 1.0 - math.exp(-t / 0.0018)
        s = 0.86 * math.sin(phase) * att * math.exp(-t / 0.060)
        s += knock[i] * 0.44 * att * math.exp(-t / 0.028)
        s += slap[i] * 0.18 * min(1.0, t / 0.001) * math.exp(-t / 0.011)
        s += rattle[i] * 0.085 * min(1.0, t / 0.004) * math.exp(-t / 0.040)
        out.append(s)
    out = chain_run(out, [biquad_coeffs("hp", 35.0, 0.7)])
    fade_tail(out, 0.03)
    write_wav("SW_TireThump.wav", out, peak=0.50)


def make_impact_thud():
    """Hard body impact (~0.62 s): sub punch + body whump + crack + metallic/scrape rattle."""
    dur = 0.62
    n = int(SR * dur)
    rnd = random.Random(8080)
    whump = rms_norm(chain_run(noise(n, 8081), [biquad_coeffs("bp", 190.0, 0.65)]), 1.0, n)
    crack = rms_norm(chain_run(noise(n, 8082), [biquad_coeffs("bp", 950.0, 0.7)]), 1.0, n)
    scrape = rms_norm(chain_run(noise(n, 8083), [biquad_coeffs("bp", 2800.0, 0.7), biquad_coeffs("lp", 5200.0, 0.7)]), 1.0, n)
    metal_modes = [(1650.0, 0.30, 0.060), (2330.0, 0.26, 0.080), (3120.0, 0.22, 0.075), (4480.0, 0.17, 0.050), (5900.0, 0.10, 0.030)]
    phases = [rnd.uniform(0.0, TAU) for _ in metal_modes]
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        f = 48.0 + 85.0 * math.exp(-t / 0.045)
        phase += TAU * f / SR
        att = 1.0 - math.exp(-t / 0.002)
        s = 0.90 * math.sin(phase) * att * math.exp(-t / 0.110)
        s += whump[i] * 0.58 * att * math.exp(-t / 0.085)
        s += crack[i] * 0.26 * att * math.exp(-t / 0.025)
        s += scrape[i] * 0.085 * min(1.0, t / 0.01) * math.exp(-t / 0.12)
        rattle = 0.0
        for (fm, am, dm), ph in zip(metal_modes, phases):
            rattle += am * math.sin(TAU * fm * t + ph) * math.exp(-t / dm)
        s += rattle * 0.19 * min(1.0, t / 0.004) * (0.72 + 0.28 * math.sin(TAU * 37.0 * t + 0.5))
        out.append(s)
    out = chain_run(out, [biquad_coeffs("hp", 30.0, 0.7)])
    fade_tail(out, 0.05)
    write_wav("SW_ImpactThud.wav", out, peak=0.60)


def make_halo_chime():
    """Golden halo reward (~0.95 s): rising A-flat major bell arpeggio with shimmer and tail."""
    dur = 0.95
    n = int(SR * dur)
    # Ab major: Ab5, C6, Eb6, Ab6, C7
    notes = [(0.000, 830.61, 0.85), (0.060, 1046.50, 0.74), (0.120, 1244.51, 0.62),
             (0.195, 1661.22, 0.50), (0.280, 2093.00, 0.36)]
    partials = [(1.0, 1.00, 0.34), (2.01, 0.28, 0.20), (3.03, 0.14, 0.115), (4.20, 0.07, 0.070)]
    dry = [0.0] * n
    for start, f0, amp in notes:
        s0 = int(start * SR)
        for i in range(s0, n):
            t = i / SR - start
            if t < 0.0:
                continue
            att = 1.0 - math.exp(-t / 0.003)
            v = 0.0
            for ratio, a, dec in partials:
                f = f0 * ratio
                if f > 9000.0:
                    continue
                v += a * math.sin(TAU * f * t) * math.exp(-t / dec)
            dry[i] += v * amp * att
    # warm low body (Ab3) just for weight, kept soft so the music's bass stays clean
    for i in range(n):
        t = i / SR
        dry[i] += 0.16 * math.sin(TAU * 207.65 * t) * math.exp(-t / 0.16) * (1.0 - math.exp(-t / 0.004))
    # simple early-reflection tail: low-passed delayed copies
    out = [dry[i] * 0.82 for i in range(n)]
    for delay_s, gain in ((0.043, 0.24), (0.079, 0.18), (0.127, 0.12), (0.181, 0.08)):
        d = int(delay_s * SR)
        for i in range(d, n):
            out[i] += dry[i - d] * gain
    out = chain_run(out, [biquad_coeffs("lp", 7000.0, 0.7), biquad_coeffs("hp", 90.0, 0.7)])
    # airy golden shimmer sweep
    shimmer = svf_bandpass(noise(n, 9001), lambda u: 3000.0 + 1800.0 * smoothstep(0.0, 0.28, u), q=1.1)
    shimmer = rms_norm(shimmer, 1.0, n)
    for i in range(n):
        t = i / SR
        env = smoothstep(0.0, 0.035, t) * math.exp(-max(0.0, t - 0.035) / 0.22)
        out[i] += shimmer[i] * 0.072 * env
    fade_tail(out, 0.12)
    write_wav("SW_HaloChime.wav", out, peak=0.44)


def make_siren():
    """Police cruiser two-tone wail loop (1.2 s, phase-continuous).

    f(t) = 870 + 110 * w(t) with w a zero-mean odd-harmonic smoothed square of period 0.6 s, so
    the mean over the loop is exactly 870 Hz -> 1044 cycles in 1.2 s and the seam is continuous.
    Two slightly detuned voices + a 6 Hz tremolo give it the classic American cruiser wail without
    harsh pure-tone squeal.
    """
    dur = 1.2
    n = int(SR * dur)
    ph = 0.0
    ph2 = 0.0
    out = [0.0] * n
    k_th = math.tanh(1.7)
    for i in range(n):
        t = i / SR
        w = math.tanh(1.7 * math.sin(TAU * t / 0.6)) / k_th
        f = 870.0 + 110.0 * w
        ph += TAU * f / SR
        # second voice detuned by exactly 3 cycles per loop (1044 -> 1047) to keep the seam phase-continuous
        ph2 += TAU * (f * (1047.0 / 1044.0)) / SR
        v = math.sin(ph) + 0.40 * math.sin(2.0 * ph + 0.35) + 0.16 * math.sin(3.0 * ph + 0.8)
        v += 0.42 * (math.sin(ph2) + 0.32 * math.sin(2.0 * ph2 + 0.2))
        # 5 Hz motor tremolo = 6 whole cycles per 1.2 s loop
        trem = 0.86 + 0.14 * math.sin(TAU * 5.0 * t)
        out[i] = v * trem
    out = chain_run(out, [biquad_coeffs("hp", 170.0, 0.7), biquad_coeffs("lp", 4200.0, 0.7)])
    write_wav("SW_Siren.wav", out, peak=0.50, loop=True)


if __name__ == "__main__":
    make_tire_scrub()
    make_wind()
    make_chain_whir()
    make_skid_chirp()
    make_exit_whoosh()
    make_can_clank()
    make_tire_thump()
    make_impact_thud()
    make_halo_chime()
    make_siren()
