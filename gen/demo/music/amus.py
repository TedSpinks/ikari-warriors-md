"""Python emulation of the Amiga Ikari Warriors music player ($1fe44, sequencer $201b8, voice update $1ff96).
Data from ram_r1000.bin. play(tune) yields per-frame state for 4 voices."""
import numpy as np
M=bytearray(open('@WORK@/ikari/ram_r1000.bin','rb').read())
A3=0x1fd68
def rb(a): return M[a]
def rw(a): return int.from_bytes(M[a:a+2],'big')
def sb(x): x&=255; return x-256 if x>127 else x
PER=[rw(0x20030+2*i) for i in range(72)]
def inst(i):
    a=0x20dee+10*i
    return dict(pw=rw(a),off=int.from_bytes(M[a+2:a+6],'big'),ln=rw(a+6),lp=int.from_bytes(M[a+8:a+10],'big',signed=True))
class V: pass
# per-tune tempo override (the player adds tempo/256 sequencer ticks per 60 Hz frame).  Measured against the arcade
# (note-onset alignment): tune 0 (64) already matches arcade $41 (loop 3936 vs 3926 frames); tune 1 (44) runs 1.18x and
# tune 2 (52) 1.26x faster than the arcade's $79 / $60, so they get 37 and 41.  Empty dict = original Amiga tempos.
import os as _os
TEMPO_OVERRIDE={} if _os.environ.get('AMIGA_TEMPO')=='1' else {1:37, 2:41}
def new_voices(t):
    a=0x20437+18*t; tempo=TEMPO_OVERRIDE.get(t,M[a]); vs=[]
    for v in range(4):
        b=a+1+4*v; x=V(); x.__dict__.update(dict(flags=0,pos=0,ln=M[b],lp=M[b+1],so=rw(b+2),
            slide=0,sacc=0,ec=0,eid=0,ecnt=0,vol=0,vvol=0xff,dur=1,durr=0,sdel=0,note=0,vrng=0,vspd=0,vpos=0,tr=0,ins=0,arps=0,arpp=0,cins=0,
            trig=0,period=0,pvol=0,stopped=False,keyon=False))
        x.pp=A3+rw(A3+x.so)
        vs.append(x)
    return tempo,vs
ARPBASE=0x2046d
def env_start(x):
    d0=M[0x20473+x.eid]; x.ec=d0; x.vol=M[0x20481+d0]; x.ecnt=1
def env_frame(x):
    if x.ecnt==0: return
    d0=x.ec; x.ecnt-=1
    if x.ecnt==0:
        x.ecnt=M[0x20481+d0+1]
        if x.ecnt==0: return
        d0+=2; x.ec=d0
    x.vol=(x.vol+M[0x20481+d0])&255
def seq_tick(x,state):
    # $87 jumps to $20104 (moveq #0,d3 + stop-all), which ends the dbra over the voices: the voices after the one that hit $87 are
    # not ticked in that frame (checked against the original; no audible effect, music DMA is switched off at once)
    if x.stopped or state['stop']: return
    x.dur-=1
    if x.dur&255:
        x.dur&=255
        if x.flags&8:
            if x.flags&0x80: x.note=(x.note-1)&255
            else: x.note=(x.note+1)&255
        return
    x.dur=0
    x.flags&=0x50
    p=x.pp
    while True:
        b=M[p]; p+=1
        if b<0x90:
            if b>=0x80:
                c=b
                if c==0x80:   # rest
                    x.cins=0; x.trig=2; x.keyon=True; break
                elif c==0x81: x.flags=0
                elif c==0x82: x.slide=rw(p); p+=2; x.sacc=0; x.flags|=4; x.sdel=M[p]; p+=1
                elif c==0x83: x.flags|=0x88
                elif c==0x84: x.flags|=0x08
                elif c==0x85:
                    d0=(x.pos+2)&255
                    if d0==x.ln: d0=x.lp
                    x.pos=d0; p=A3+rw(A3+x.so+d0)
                elif c==0x86: x.vspd=M[p]; x.vpos=M[p+1]; x.vrng=(2*M[p+1])&255; p+=2; x.flags|=0x40
                elif c==0x87: state['stop']=True; x.pp=p; return
                elif c==0x88: x.tr=M[p]; p+=1
                elif c==0x89: p+=1
                elif c==0x8a: x.flags|=0x20
                elif c==0x8b: p+=3; x.ins=1
                elif c==0x8c: x.vvol=M[p]; p+=1
                elif c==0x8d: x.flags|=0x02
                else: raise Exception('cmd %x at %x'%(c,p-1))
                continue
            # note
            x.note=b
            if not x.flags&2: env_start(x)
            x.arpp=x.arps; x.cins=x.ins
            if not x.flags&0x20: x.trig=2; x.keyon=True
            break
        d0=(b+0x20)&255
        if b>=0xe0: x.durr=d0+1; continue
        d0=(d0+0x20)&255
        if b>=0xc0: x.eid=d0; continue
        d0=(d0+0x20)&255
        if b>=0xa0: x.ins=d0; continue
        x.arps=M[0x2037c+((d0)&0xff)]   # $90..$9f
    x.dur=x.durr; x.pp=p
def voice_frame(x):
    i=inst(x.cins); d2=i['pw']
    x.pvol=((x.vol>>2)*0xff*x.vvol)>>16
    env_frame(x)
    d1=(x.arpp+1)&255
    d0=M[ARPBASE+d1]
    if d0&0x80:
        d0=(d0+1)&255
        if d0==0: pass
        else: d1=x.arps; d0=(d0-0x81)&255; x.arpp=d1
    else: x.arpp=d1
    idx=(d0+x.note+x.tr)&255
    x.idx=idx
    per=(((PER[idx] if idx<72 else 0)*d2)<<3)>>16
    if x.flags&0x40:
        d0=x.vspd
        if d0==0: d0=x.flags&1
        d2v=x.vrng
        if x.flags&0x10:
            d0=(d0+x.vpos)&255; x.vpos=d0
        else:
            x.vpos=(x.vpos-d0)&255
        if d0==d2v: x.flags^=0x10
        h=d2v>>1
        r=(d0-h)
        per+= r if r>=0 else r   # signed byte offset
        per&=0xffff
    x.flags^=1
    if x.flags&4:
        if x.sdel==0:
            x.sacc=(x.sacc+x.slide)&0xffff
            per=(per+x.sacc)&0xffff
        else: x.sdel-=1
    x.period=per
def play(t,frames):
    tempo,vs=new_voices(t); acc=0xff; state={'stop':False}; out=[]
    for f in range(frames):
        for x in vs: x.keyon=False
        for x in vs: voice_frame(x)
        acc+=tempo
        if acc>255 and not state['stop']:
            acc&=255
            for x in reversed(vs): seq_tick(x,state)
        else: acc&=255
        out.append([(x.cins,x.idx,x.period,x.pvol,x.keyon) for x in vs])
        if state['stop']: break
    return out
