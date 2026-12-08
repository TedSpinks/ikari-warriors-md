#!/usr/bin/env python3
"""Arcade songs -> MD+ CD-audio tracks (44.1 kHz stereo 16-bit WAV) + .cue.
Input: the arcade renders (arcade/sndb/ren/cmdXX.wav, mono 48 kHz, exactly 800 samples per 1/60 s frame).
Usage: mdtracks.py OUTDIR ROMNAME [ROMNAME2 ...]  -> OUTDIR/ikari_mdplus_NN.wav plus one OUTDIR/ROMNAME.cue per ROM (the cue must be named after the ROM)"""
import sys, os, wave
import numpy as np
from scipy.signal import resample_poly
REN=os.environ.get('IKARI_REN','@WORK@/arcade/sndb/ren/')
if not REN.endswith('/'): REN+='/'
SECT=588                       # samples per CD sector (1/75 s)
GAIN_PEAK=0.85                 # loudest song peaks here; songs keep their relative levels
# (track, arcade command, intro frames or None, loop frames or None, name)
TRACKS=[(1,0x41,400,3926,'main song'),(2,0x60,None,None,'game over'),(3,0x70,None,None,'title'),(4,0x79,None,None,'name entry'),(5,0x48,100,2272,'gate song')]
def load(cmd):
    w=wave.open(REN+'cmd%02x.wav'%cmd); assert w.getframerate()==48000 and w.getnchannels()==1
    return np.frombuffer(w.readframes(w.getnframes()),dtype=np.int16).astype(np.float64)
def to441(x): return resample_poly(x,147,160)            # 800 -> 735 samples per frame
def fit(x,n):                                           # resample x to exactly n samples (tiny rate change)
    from scipy.signal import resample
    return resample(x,n) if len(x)!=n else x
def build(cmd,intro,loop):
    a=load(cmd)
    if cmd==0x60:   # the arcade command $60 runs on into the name entry tune (starts at frame ~306, silence from 249): keep the game over jingle only, 250 frames with a 4-frame fade
        a=a[:250*800].copy(); nf=4*800; a[-nf:]*=np.linspace(1,0,nf)
    if loop:
        total=(intro+loop)*800
        if len(a)<total: a=np.concatenate([a,np.zeros(total-len(a))])
        i=to441(a[:intro*800]); l=to441(a[intro*800:total])
        ns=len(i)//SECT; assert len(i)==ns*SECT, (len(i),ns)  # 400 frames = exactly 500 sectors
        lsec=int(round(len(l)/SECT)); l=fit(l,lsec*SECT)       # loop body to a whole number of sectors (rate change ~0.01%)
        n=132; w=np.linspace(0,1,n); l=l.copy(); l[-n:]=l[-n:]*(1-w)+i[-n:]*w   # 3 ms crossfade into the intro's last samples: the wrap (loop end -> sector 500) is then click-free
        return np.concatenate([i,l]), ns
    x=to441(a); ns=-(-len(x)//SECT); x=np.concatenate([x,np.zeros(ns*SECT-len(x))])
    return x, None
def main(out,names):
    os.makedirs(out,exist_ok=True)
    built=[(t,)+build(c,i,l)+(nm,) for (t,c,i,l,nm) in TRACKS]
    peak=max(np.abs(b[1]).max() for b in built); g=GAIN_PEAK*32767/peak
    cue=[]
    for (t,x,loopsec,nm) in built:
        fn='ikari_mdplus_%02d.wav'%t
        s=np.clip(np.round(x*g),-32768,32767).astype(np.int16)
        st=np.repeat(s[:,None],2,axis=1)
        w=wave.open(os.path.join(out,fn),'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(st.tobytes()); w.close()
        cue.append('FILE "%s" WAVE\n  TRACK %02d AUDIO\n    REM %s\n    INDEX 01 00:00:00\n'%(fn,t,'LOOP %d'%loopsec if loopsec else 'NOLOOP'))
        print(t,nm,'%.2f s'%(len(x)/44100),'sectors',len(x)//SECT,'loop' if loopsec else 'once')
    for name in names: open(os.path.join(out,name+'.cue'),'w').write(''.join(cue))
    print('gain',round(g,3))
if __name__=='__main__': main(sys.argv[1],sys.argv[2:])
