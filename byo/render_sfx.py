#!/usr/bin/env python3
"""Render the Amiga game's sound effects from the player's own disk (no emulator).

Inputs: the memory image extract.py writes (it holds the sound area with the samples and the instrument table) and
sfx_frames.json (ours: for each effect, which sample it plays and its pitch and volume in every frame, measured in the
running game). Output: data/sound/sfxNN_s8_14700hz.raw in the format gen_snd.py reads, plus the
two tank-engine units syn_b6 / syn_b7 at 13317 Hz.

Usage: render_sfx.py MEMORY_IMAGE sfx_frames.json OUTDIR
"""
import sys, os, json
import numpy as np
from scipy.signal import butter, lfilter

PAULA = 3579545          # NTSC Paula clock: a sample is played every <period> clock ticks
RATE = 44100             # render rate
FRAME = RATE / 60.0      # the game updates pitch and volume once per 60 Hz frame
SND = 0x1fd68            # sound area: instrument table at $20dee, offsets are relative to this


def instrument(mem, i):
    a = 0x20dee + 10 * i
    off = int.from_bytes(mem[a + 2:a + 6], 'big')
    ln = int.from_bytes(mem[a + 6:a + 8], 'big')
    loop = int.from_bytes(mem[a + 8:a + 10], 'big', signed=True)
    s = np.frombuffer(bytes(mem[SND + off:SND + off + ln]), dtype=np.int8).astype(np.float64)
    return s, loop >= 0          # loop -1 = one-shot (then silence), otherwise the whole buffer repeats


def render(mem, fx, tail=0):
    """the sound chip: the sample is held until the next one is due (no interpolation), volume 0..64.
    The sound stops when the effect's timer ends (the original goes silent right after the last active frame). tail=N would hold the last pitch and volume N frames longer."""
    s, loops = instrument(mem, fx['instrument'])
    out = []
    pos = 0.0
    fr = fx['frames'] + [fx['frames'][-1]] * tail if fx['frames'] else []
    for k, (period, vol) in enumerate(fr):
        n = int(round((k + 1) * FRAME)) - int(round(k * FRAME))
        step = PAULA / period / RATE
        idx = pos + step * np.arange(n)
        pos += step * n
        if loops:
            v = s[(idx.astype(np.int64)) % len(s)]
        else:
            ii = idx.astype(np.int64)
            v = np.where(ii < len(s), s[np.minimum(ii, len(s) - 1)], 0.0)
        out.append(v * (vol >> 2) / 64.0)
    y = np.concatenate(out) if out else np.zeros(0)
    # the Amiga 500's fixed output filter (one-pole low-pass, about 4.4 kHz), as on the real machine
    b, a = butter(1, 4420 / (RATE / 2))
    return lfilter(b, a, y)


def to_14700(y, level=1.0):
    """stored as gen_snd.py reads it: average every 3 samples (44100 -> 14700 Hz), peak at 127, signed 8-bit.
    level (the port's mix level) raises it further; the few peaks that would go over are
    rounded off smoothly instead of clipped."""
    nz = np.where(np.abs(y) > 1e-9)[0]
    y = y[:nz[-1] + 1] if len(nz) else y[:1]
    y = y[:len(y) // 3 * 3].reshape(-1, 3).mean(1)
    pk = max(1e-9, np.abs(y).max())
    y = y / pk * 127 * level
    knee = 100.0                                   # above this, compress smoothly towards 127
    over = np.abs(y) > knee
    y[over] = np.sign(y[over]) * (knee + 27 * np.tanh((np.abs(y[over]) - knee) / 27))
    return np.clip(np.round(y), -128, 127).astype(np.int8)


RESTART_GAP = 1.0   # frames of silence after the game restarts a sound (the channel is switched off for a frame:
                    # effect 6 restarted every 2 frames gives sound, ~1 frame silence, sound, ...)


def channels(mem, rows, gap=RESTART_GAP):
    """several sound channels from a per-frame list rows[frame][channel] = [on, sample, period, volume]: a channel
    restarts when it switches on, changes sample or its volume jumps back up; after a restart it is silent for `gap`
    frames, then plays the sample from its start; pitch and volume change at frame boundaries. Returns 44.1 kHz mono."""
    T = int(len(rows) * FRAME) + 1
    out = np.zeros(T)
    for ch in range(len(rows[0])):
        pos, last, quiet = 0.0, None, -1.0
        for j, row in enumerate(rows):
            on, inst, per, vol = row[ch]
            a, b = int(round(j * FRAME)), int(round((j + 1) * FRAME))
            if not on or per < 100:
                last = None
                continue
            if last is None or last[0] != inst or vol > last[1]:
                pos, quiet = 0.0, a + gap * FRAME
            last = (inst, vol)
            s, loops = instrument(mem, inst)
            t = max(a, int(round(quiet)))
            if t >= b:
                continue
            n = b - t
            step = PAULA / per / RATE
            ii = (pos + step * np.arange(n)).astype(np.int64)
            pos += step * n
            v = s[ii % len(s)] if loops else np.where(ii < len(s), s[np.minimum(ii, len(s) - 1)], 0.0)
            out[t:b] += v * (vol >> 2) / 64.0
    b_, a_ = butter(1, 4420 / (RATE / 2))
    return lfilter(b_, a_, out)


def a_loudness(u, sr=13317):
    """loudness as the ear hears it (A-weighted RMS) of a repeating unit"""
    x = np.tile(u - u.mean(), 16)
    X = np.fft.rfft(x)
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / sr), 1e-3)
    f2 = f * f
    ra = 12194 ** 2 * f2 * f2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2))
    return np.sqrt((np.abs(X * ra) ** 2).sum() / len(x) ** 2 * 2)


ENGINE_LOUDNESS = {'driving': 16.83, 'steering': 20.29}   # the port's engine levels (A-weighted, set by ear;
                                                         # ours, not game data)


def to_unit(y44, start, frames, loud):
    from scipy.signal import resample_poly
    y = resample_poly(y44, 13317, 44100)
    n = 222 * frames                                   # 222 samples per frame at 13317 Hz
    u = y[start:start + n]
    u = u * loud / max(1e-9, a_loudness(u))
    return np.clip(np.round(u), -128, 127).astype(np.int8)


def engine_driving(mem, fx):
    """driving up/down: the game restarts effect 6 every 2 frames on one channel; a steady 2-frame unit"""
    y = np.zeros(int(8 * FRAME) + 1)
    for r0 in range(0, 8, 2):
        seg = channels(mem, [[[1, fx['instrument']] + fx['frames'][k]] for k in range(2)])
        a = int(round(r0 * FRAME))
        y[a:a + len(seg)] = seg[:len(y) - a]
    return to_unit(y, 4 * 222, 2, ENGINE_LOUDNESS['driving'])


def engine_steering(mem, fx):
    """steering: effect 6 on two channels (left and right), each restarted every 4 frames, the second 2 frames after the
    first (channel logs of the original). Measured in the original's audio:
    each channel plays for 3 frames from the start of the sample (the sample loops on its own every ~2.1 frames) and
    is silent for 1; each burst starts on the lower pitch (period 944) and alternates every frame; the second channel
    starts 2 frames + 5 samples (at 44.1 kHz) after the first. A 4-frame unit, mixed to mono."""
    s, _ = instrument(mem, fx['instrument'])
    per = sorted({p for p, v in fx['frames'][:2]})          # [944, 1024]: the burst starts on the lower period
    n = int(round(4 * FRAME))
    one = np.zeros(n)
    pos = 0.0
    for k in range(int(round(3 * FRAME))):
        one[k] = s[int(pos) % len(s)]
        pos += PAULA / per[int(k // FRAME) % 2] / RATE
    mix = one + np.roll(one, int(round(2 * FRAME)) + 5)
    b_, a_ = butter(1, 4420 / (RATE / 2))
    y = lfilter(b_, a_, np.tile(mix - mix.mean(), 3))     # filter the repeating unit (no DC offset), keep a middle copy
    return to_unit(y, 888, 4, ENGINE_LOUDNESS['steering'])


def main():
    mem = open(sys.argv[1], 'rb').read()
    frames = json.load(open(sys.argv[2]))
    out = sys.argv[3]
    os.makedirs(out, exist_ok=True)
    for n, fx in frames.items():
        if not n.isdigit():
            continue
        open(os.path.join(out, 'sfx%02d_s8_14700hz.raw' % int(n)), 'wb').write(to_14700(render(mem, fx), fx.get('level', 1.0)).tobytes())
    open(os.path.join(out, 'syn_b6_s8_13317hz.raw'), 'wb').write(engine_driving(mem, frames['6']).tobytes())
    open(os.path.join(out, 'syn_b7_s8_13317hz.raw'), 'wb').write(engine_steering(mem, frames['6']).tobytes())
    print('rendered', sum(k.isdigit() for k in frames), 'effects and 2 engine units to', out)


if __name__ == '__main__':
    main()
