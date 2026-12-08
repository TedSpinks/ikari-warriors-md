#!/usr/bin/env python3
"""Renders the MD+ music from the player's own arcade ROM set with MAME (optional).

  render_tracks.py ikari.zip OUTDIR [--mame PATH] [--fps 60]

For each music command (see mdtracks.TRACKS) MAME is started with the ikari ROM set, mame_inject.lua sends the command
to the sound CPU and MAME writes the sound to a WAV (-wavwrite, 48 kHz). The result is OUTDIR/cmdXX.wav: mono 16-bit,
48 kHz, starting at the moment of the command, trimmed to exactly 800 samples per 1/60 s frame like the renders
mdtracks.py reads. Needs MAME 0.2xx or newer (the 'ikari' set). Nothing from the ROMs is stored in the output folder
except the rendered sound.
"""
import sys, os, subprocess, shutil, tempfile, argparse, wave
import numpy as np

# (command, seconds to record): the main song loops after 400+3926 frames (about 72 s), the gate song 100+2272, the rest are short
CMDS = {0x41: 130, 0x48: 70, 0x60: 8, 0x70: 25, 0x79: 45}

def read_wav(p):
    w = wave.open(p)
    assert w.getsampwidth() == 2
    a = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels())
    return w.getframerate(), a

def render(mame, zipfile, cmd, secs, work, fps, logdir='.'):
    here = os.path.dirname(os.path.abspath(__file__))
    rp = os.path.join(work, 'roms'); os.makedirs(rp, exist_ok=True)
    shutil.copy(zipfile, os.path.join(rp, 'ikari.zip'))
    wav = os.path.join(work, 'raw%02x.wav' % cmd); stamp = os.path.join(work, 'stamp%02x.txt' % cmd)
    env = dict(os.environ, IKARI_CMD=str(cmd), IKARI_SECONDS=str(secs), IKARI_STAMP=stamp, IKARI_LOG=os.path.join(logdir, 'cmd%02x.log' % cmd))
    args = [mame, 'ikari', '-rompath', rp, '-video', 'none', '-nothrottle', '-seconds_to_run', str(int(secs + 30)), '-samplerate', '48000', '-wavwrite', wav,
            '-autoboot_script', os.path.join(here, 'mame_inject.lua'), '-skip_gameinfo', '-nvram_directory', work,
            '-cfg_directory', work, '-snapshot_directory', work]
    r = subprocess.run(args, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not os.path.exists(wav) or not os.path.exists(stamp):
        sys.exit('MAME did not produce the sound (exit %d):\n%s' % (r.returncode, r.stdout[-1500:]))
    rate, a = read_wav(wav)
    t0 = float(open(stamp).read())
    x = a[:, 0].astype(np.float64)
    if rate != 48000:
        from scipy.signal import resample_poly
        from math import gcd
        g = gcd(48000, rate); x = resample_poly(x, 48000 // g, rate // g)
    x = x[int(round(t0 * 48000)):]
    # the game clock rate: 800 samples per frame at 60 Hz; if the emulated frame rate differs, stretch to 60 Hz frames
    if abs(fps - 60.0) > 1e-6:
        from scipy.signal import resample
        x = resample(x, int(round(len(x) * fps / 60.0)))
    nz = np.nonzero(np.abs(x) > 30)[0]
    n = ((nz[-1] // 800) + 1) * 800 if len(nz) else 800
    return np.round(x[:n]).clip(-32768, 32767).astype(np.int16)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('zip'); ap.add_argument('out')
    ap.add_argument('--mame', default=shutil.which('mame') or 'mame'); ap.add_argument('--fps', type=float, default=60.0)
    ap.add_argument('--only', help='comma separated hex commands, e.g. 41,48')
    o = ap.parse_args()
    if not shutil.which(o.mame) and not os.path.exists(o.mame): sys.exit('MAME not found (use --mame PATH)')
    os.makedirs(o.out, exist_ok=True)
    import scipy.io.wavfile as W
    sel = [int(s, 16) for s in o.only.split(',')] if o.only else sorted(CMDS)
    for cmd in sel:
        with tempfile.TemporaryDirectory() as work:
            x = render(o.mame, o.zip, cmd, CMDS[cmd], work, o.fps, o.out)
        W.write(os.path.join(o.out, 'cmd%02x.wav' % cmd), 48000, x)
        print('cmd %02x: %.1f s (%d frames)' % (cmd, len(x) / 48000, len(x) // 800))
if __name__ == '__main__': main()
