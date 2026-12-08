#!/usr/bin/env python3
"""Amiga tunes -> XGM2 (single track, compiled .xgc layout) for the Z80 XGM2 driver.
Tone voices 0-2 -> YM2612 channels 1-3 (algorithm 7: four sine carriers at the strongest harmonics of the Amiga waveform, per-frame pitch and level);
drums / pitched samples (instruments 9, 10, 11) -> XGM2 PCM channels (SID table + SDAT)."""
import sys, os, math, numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import amus
from scipy.signal import resample_poly
from math import gcd
FMCLK=7670453; FM_BASE=FMCLK/144.0
RATE_FULL=13317; RATE_HALF=6658   # XGM2 PCM rates (the half-rate flag plays every sample twice)
AMI=3579545.0
# the Amiga tunes sit ~30 cents sharp of A440 (median of all note pitches: +29..+31 cents for tunes 0-2) while the arcade
# tunes are at A440 (-2..0 cents); every music pitch (FM notes and PCM sample rates) is scaled by TUNE (TUNE_CENTS=0 for the Amiga pitch)
TUNE=2**(float(os.environ.get('TUNE_CENTS','-30'))/1200.0)
TLSTEP=0.75   # dB per TL step
# global trims (set by listening and measurement)
FM_GAIN_DB=float(os.environ.get('FM_GAIN_DB','-2'))
PCM_GAIN=float(os.environ.get('PCM_GAIN','0.9'))
LP_HZ=float(os.environ.get('LP_HZ','4500'))
# stereo: YM2612 $B4 pan per FM voice (bit 7 = left, bit 6 = right).  The arcade is mono (both OPL chips on one output);
# this follows the Amiga's Paula layout for the voices it has (voice 0 = Paula 0 left, voice 2 = Paula 2 right) and keeps the busiest
# voice 1 in the centre (YM2612 pan is hard L / R / both only).  PCM (drums + effects) shares the DAC and stays centre.  STEREO=0: all centre.
PAN=[0x80,0xC0,0x40] if os.environ.get('STEREO','1')=='1' else [0xC0,0xC0,0xC0]

def wave(i):
    d=amus.inst(i); return np.array([amus.sb(amus.M[amus.A3+d['off']+k]) for k in range(d['ln'])],float)/128.0
def harmonics(i):
    w=wave(i); n=len(w); F=np.fft.rfft(w)/n*2
    amps=[(abs(F[h]),h) for h in range(1,min(16,n//2))]
    rms_all=float(np.sqrt(np.mean(w**2)))
    top=sorted(amps,reverse=True)[:4]
    top.sort(key=lambda t:t[1])
    return top,n,rms_all
TONE={}
for i in (2,3,5):
    top,n,r=harmonics(i); TONE[i]=dict(h=[h for a,h in top],a=[a for a,h in top],n=n,rms=r)

def fm_freq(f):
    """YM2612 block / fnum for frequency f (Hz) of the channel's base operator"""
    if f<=0: return 0,0
    for blk in range(0,8):
        fnum=int(round(f*(1<<(21-blk))/FM_BASE))
        if fnum<2048: 
            if fnum<1 and blk<7: continue
            return blk,max(1,fnum)
    return 7,2047
def tl_for(amp,att_db):
    """TL for an operator whose output amplitude is amp (1.0 = an operator at TL 0), plus extra attenuation"""
    if amp<=1e-6: return 127
    db=-20*math.log10(amp)+att_db-FM_GAIN_DB
    return max(0,min(127,int(round(db/TLSTEP))))
def patch_regs(i,ch,att_db):
    """register writes (reg,val) for channel ch (0-2, port 0): alg 7, 4 carriers, instant attack, sustained"""
    t=TONE[i]; w=[]
    w.append((0xB0+ch,0x07)); w.append((0xB4+ch,PAN[ch]))
    for k in range(4):
        off=4*k+ch
        mul=t['h'][k] if k<len(t['h']) else 1
        amp=t['a'][k] if k<len(t['a']) else 0.0
        w.append((0x30+off,mul&15))
        w.append((0x40+off,tl_for(amp,att_db)))
        w.append((0x50+off,0x1F))    # AR 31
        w.append((0x60+off,0x00))    # D1R 0
        w.append((0x70+off,0x00))    # D2R 0
        w.append((0x80+off,0x0F))    # SL 0, RR 15
        w.append((0x90+off,0x00))
    return w
def tl_regs(i,ch,att_db):
    t=TONE[i]
    return [(0x40+4*k+ch,tl_for(t['a'][k] if k<len(t['a']) else 0.0,att_db)) for k in range(4)]

def att_of(pvol):
    return -20*math.log10(max(pvol,1)/64.0)
class PCMBank:
    def __init__(s): s.items=[]; s.map={}
    def get(s,ins,period,pvol):
        pq=int(round(pvol/8.0)*8) if pvol<62 else 62
        key=(ins,period,pq)
        if key in s.map: return s.map[key]
        raw=wave(ins); rate=AMI*TUNE/period
        from scipy.signal import butter,lfilter
        bb,aa=butter(2,min(0.95,LP_HZ/(rate/2.0))); raw=lfilter(bb,aa,raw)   # the Amiga's output filters
        half = rate<=7200
        tgt=RATE_HALF if half else RATE_FULL
        g=gcd(int(tgt),int(round(rate))); 
        y=resample_poly(raw,int(tgt)//g,int(round(rate))//g) if True else raw
        y=y*(pq/64.0)*PCM_GAIN
        pk=np.max(np.abs(y)); 
        if pk>0.99: y*=0.99/pk
        b=np.round(y*127).astype(np.int8)
        n=(len(b)+255)//256*256
        z=np.zeros(n,np.int8); z[:len(b)]=b
        s.items.append((z,half,len(b)/ (tgt if True else 1))); s.map[key]=len(s.items); return s.map[key]

def build(t,frames,loop_start=None,loop=True):
    ls=loop_start if loop_start is not None else 0
    rows=amus.play(t,frames)
    N=len(rows); bank=PCMBank()
    cmds=[[] for _ in range(N)]   # per frame list of byte strings
    # state tracking
    cur_patch=[None]*3; cur_att=[None]*3; cur_fr=[None]*3; keyed=[False]*3
    pcm_end=[0,0]   # frame when each music PCM channel is free
    def W(f,regs,port=0):
        for k in range(0,len(regs),8):
            ch=regs[k:k+8]
            b=bytearray([0xE0|(port<<3)|(len(ch)-1)])
            for r,v in ch: b+=bytes([r,v])
            cmds[f].append(bytes(b))
    def freq_cmd(f,v,blk,fnum,off=False,on=False):
        if off: cmds[f].append(bytes([0xF8,v]))   # key off first
        W(f,[(0xA4+v,((blk<<3)|(fnum>>8))&0x3F),(0xA0+v,fnum&255)])
        if on: cmds[f].append(bytes([0xF8,0xF0|v]))
    for f in range(N):
        for v in range(3):
            ins,idx,per,pvol,key=rows[f][v]
            # a key-on frame carries the new instrument with the previous note's period / volume (player order): use the next frame's values
            if key and f+1<N: per,pvol=rows[f+1][v][2],rows[f+1][v][3]
            if ins in TONE:
                tn=TONE[ins]
                f0=(AMI*TUNE/per)/tn['n'] if per else 0
                blk,fnum=fm_freq(f0)
                att=att_of(pvol)
                if pvol==0:
                    if keyed[v]: cmds[f].append(bytes([0xF8,v])); keyed[v]=False
                    continue
                regs=[]
                if cur_patch[v]!=ins:
                    W(f,patch_regs(ins,v,att)); cur_patch[v]=ins; cur_att[v]=round(att/TLSTEP)
                elif cur_att[v]!=round(att/TLSTEP):
                    W(f,tl_regs(ins,v,att)); cur_att[v]=round(att/TLSTEP)
                if key or not keyed[v]:
                    freq_cmd(f,v,blk,fnum,off=True,on=True); keyed[v]=True; cur_fr[v]=(blk,fnum)
                elif cur_fr[v]!=(blk,fnum):
                    freq_cmd(f,v,blk,fnum); cur_fr[v]=(blk,fnum)
            else:
                # silence / drum: FM channel off
                if keyed[v]: cmds[f].append(bytes([0xF8,v])); keyed[v]=False
        # PCM hits (voices 0-3 with sample instruments, key-on frames)
        for v in range(4):
            ins,idx,per,pvol,key=rows[f][v]
            if key and ins in (9,10,11):
                if f+1<N: per,pvol=rows[f+1][v][2],rows[f+1][v][3]
                if pvol==0 or per==0 or per>2000: continue
                sid=bank.get(ins,per,pvol)
                z,half,dur=bank.items[sid-1]
                ch=0
                if t!=0:   # name entry / game over: no effects, use channel 1 when channel 0 is still busy
                    if pcm_end[0]>f: ch=1
                end=f+int(dur*60)+1
                pcm_end[ch]=end
                cmds[f].append(bytes([0x10|ch|(4 if half else 0),sid]))
    # stream: waits
    fm=bytearray(); last_flush=0; wait=0
    def flush_wait(n):
        while n>0:
            if n>=16:
                k=min(n,271); fm.extend(bytes([0x0F,k-16])); n-=k
            else:
                fm.append(n-1); n=0
    loop_addr=0xFFFFFF
    for f in range(N):
        if loop: 
            if f==ls: flush_wait(wait); wait=0; loop_addr=len(fm)   # the loop target: the state after frame ls-1 equals the state at the end (find_loop)
        if cmds[f]:
            flush_wait(wait); wait=0
            for c in cmds[f]: fm.extend(c)
        wait+=1
    flush_wait(wait)
    if not loop:
        for v in range(3): fm.extend(bytes([0xF8,v]))   # end of a one-shot tune: release every FM voice
        loop_addr=len(fm); fm.extend(bytes([0x0F,255]))   # then idle in a silent loop
    fm.extend(bytes([0xFF,loop_addr&255,(loop_addr>>8)&255,(loop_addr>>16)&255]))
    # PSG stream: only waits (same frame count), looping at the same frame as the FM stream
    psg=bytearray()
    def pw(n):
        while n>0:
            if n>=15:
                k=min(n,270); psg.extend(bytes([0x0E,k-15])); n-=k
            else: psg.append(n-1); n=0
    paddr=0
    if loop:
        pw(ls); paddr=len(psg); pw(N-ls)
        psg.extend(bytes([0x0F,paddr&255,(paddr>>8)&255,(paddr>>16)&255]))
    else:
        pw(N); paddr=len(psg); pw(270); psg.extend(bytes([0x0F,paddr&255,(paddr>>8)&255,(paddr>>16)&255]))
    def pad(b): return bytes(b)+bytes((-len(b))%256)
    # sample block + SID
    sdat=bytearray(); sid=[]
    for z,half,dur in bank.items:
        sid.append(len(sdat)>>8); sdat.extend((z.view(np.uint8)^0x80).tobytes() if os.environ.get('SXOR','1')=='1' else z.tobytes())
    sid.append(len(sdat)>>8)   # dummy last entry (end)
    assert len(sid)<=124
    hdr=bytearray(256)
    hdr[0]=0x10; hdr[1]=0x00
    hdr[2:4]=(len(sdat)>>8).to_bytes(2,'little')
    fmp=pad(fm); psgp=pad(psg)
    hdr[4:6]=(len(fmp)>>8).to_bytes(2,'little'); hdr[6:8]=(len(psgp)>>8).to_bytes(2,'little')
    for i in range(124): 
        v=sid[i] if i<len(sid) else 0xFFFF
        hdr[8+2*i:10+2*i]=v.to_bytes(2,'little')
    return bytes(hdr)+bytes(sdat)+fmp+psgp, dict(frames=N,fm=len(fm),samples=len(bank.items),sdat=len(sdat),psg=len(psg),fa=(loop_addr if loop else -1),pa=(paddr if loop else -1))
def find_loop(t,maxf=40000):
    tempo,vs=amus.new_voices(t); acc=0xff; st={'stop':False}; seen={}
    for f in range(maxf):
        for x in vs: x.keyon=False
        for x in vs: amus.voice_frame(x)
        acc+=tempo
        ticked=acc>255
        if acc>255:
            acc&=255
            for x in reversed(vs): amus.seq_tick(x,st)
        else: acc&=255
        if t in amus.TEMPO_OVERRIDE:   # overridden tempo: compare only tick frames and ignore the sub-tick phase (< 1 frame of jitter at the loop point)
            if not ticked: continue
        sig=(acc if t not in amus.TEMPO_OVERRIDE else 0,)+tuple(
(x.pos,x.dur,x.pp,x.flags,x.note,x.ec,x.ecnt,x.vol,x.vvol,x.eid,x.cins,x.ins,x.tr,x.arps,x.arpp,x.slide,x.sacc,x.sdel,x.vpos,x.vspd,x.vrng,x.durr) for x in vs)
        if sig in seen: return seen[sig],f
        seen[sig]=f
        if st['stop']: return None,f
    return None,maxf
if __name__=='__main__':
    for t in (0,1,2):
        s,e=find_loop(t)
        print('tune',t,'loop',s,e)
        if s is None: data,info=build(t,e+1,loop=False)
        else: data,info=build(t,e,loop_start=s,loop=True)
        D=os.path.dirname(os.path.abspath(__file__))
        open(os.path.join(D,'tune%d.xgm'%t),'wb').write(b'XGM2'+data)
        import subprocess
        r=subprocess.run(['java','-cp',os.pathsep.join(['@XGM2TOOL@','@WORK@/gen/snd/jt']),'sgdk.xgm2tool.format.LoopFix',os.path.join(D,'tune%d.xgm'%t),os.path.join(D,'tune%d.xgc'%t),str(info['fa']),str(info['pa'])],capture_output=True,text=True)
        print(' compile:',r.returncode,r.stderr.strip().splitlines()[-1:] if r.returncode else '')
        print(info,len(data))
