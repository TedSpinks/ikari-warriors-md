#!/usr/bin/env python3
"""Synthesises the two noise-like effects the Amiga version lacks: PLANE DIVE and TANK BOARDING.
Sinusoidal + noise model: per 19 ms frame a noise spectral envelope (40 log bands) and up to K sine partials,
read from data/sound/noise_params_a5.json / _b0.json.   usage: synth_noise.py synth a5|b0"""
import numpy as np, json, sys, os
SR=13317; N=1024; H=256; K=8; NB=40
D=os.path.dirname(os.path.abspath(__file__))
win=np.hanning(N)
edges=np.geomspace(60,6500,NB+1)
def synth(p,seed=1,ks=1.0):
    n=p['n']; rng=np.random.RandomState(seed); nz=rng.randn(n+2*N)
    nf=len(p['env']); fr=np.fft.rfftfreq(N,1/SR); cen=np.sqrt(edges[:-1]*edges[1:])
    out=np.zeros(n+2*N+N)
    # noise: shape white noise per frame by the band envelope (interpolated over log frequency)
    for i in range(nf):
        e=np.array(p['env'][i])+1e-3
        if p.get('eq'): e=e*10**(np.array(p['eq'])/20)
        g=np.interp(np.log(np.maximum(fr,1)),np.log(cen),e,left=e[0],right=0.0)
        s=np.fft.rfft(win*nz[i*H:i*H+N])*g/ (np.sqrt(N*0.375)+1e-9)
        out[i*H:i*H+N]+=np.fft.irfft(s)*win   # overlap-add (hann^2 * 1/1.5)
    y=out[N//2:N//2+n]/1.5
    # sines: track partials to the nearest frequency in the previous frame
    t=np.arange(n); tr=[]  # list of dicts
    ss=np.zeros(n); active=[]
    for i in range(nf):
        pk=p['peaks'][i]; new=[]
        for f,a in pk:
            best=None
            for tk in active:
                if abs(tk['f']-f)<45 and (best is None or abs(tk['f']-f)<abs(best['f']-f)) and not tk.get('used'): best=tk
            if best: best['used']=True; new.append({'f0':best['f'],'a0':best['a'],'f':f,'a':a,'ph':best['ph'],'t0':i*H,'cont':True})
            else: new.append({'f0':f,'a0':0.0,'f':f,'a':a,'ph':0.0,'t0':i*H,'cont':False})
        for tk in active: pass
        # render the segment [i*H, (i+1)*H) with linear interpolation of f, a from the previous frame's value to this one
        seg=np.arange(H); u=seg/H
        for tk in new:
            f=tk['f0']+(tk['f']-tk['f0'])*u; a=tk['a0']+(tk['a']-tk['a0'])*u
            ph=tk['ph']+2*np.pi*np.cumsum(f)/SR
            a0=i*H-N//2
            lo=max(0,a0); hi=min(n,a0+H)
            if hi>lo: ss[lo:hi]+= (a*np.sin(ph))[lo-a0:hi-a0]
            tk['ph']=float(ph[-1])
        # fresh tracks only keep the last state
        active=[{'f':tk['f'],'a':tk['a'],'ph':tk['ph']} for tk in new]
    ss*= 2.0/ (N*0.5)   # magnitude of a hann-windowed sine peak = A*N/4 -> amplitude A=m*4/N
    y=y+ss*ks
    # level: match the analysis RMS per frame
    r=np.array(p['rms']); env=np.interp(np.arange(n),(np.arange(nf))*H-N//2+N//2,r)
    w=int(0.02*SR); sm=np.sqrt(np.convolve(y**2,np.ones(w)/w,'same')+1e-9)
    y=y/sm*env
    md=p.get('mod')
    if md: y=y*(1+md[1]*np.cos(2*np.pi*md[0]*np.arange(n)/SR))   # the plane's ~31 Hz amplitude flutter
    return y
KS={'a5':1.5,'b0':0.5}
MOD={'a5':[31.4,0.12]}   # the plane dive has a 31 Hz flutter, depth 0.12
if __name__=='__main__':
    cmd,name=sys.argv[1],sys.argv[2]   # usage: synth_noise.py synth a5|b0
    pj=os.path.join(D,'data/sound/noise_params_%s.json'%name)
    p=json.load(open(pj)); p['mod']=MOD.get(name); y=synth(p,ks=KS[name]); pk=np.abs(y).max(); y=y*(120/pk if pk>120 else 1)
    np.round(y).astype(np.int8).tofile(os.path.join(D,'data/sound/syn_%s_s8_13317hz.raw'%{'a5':'c5','b0':'d0'}[name]))
