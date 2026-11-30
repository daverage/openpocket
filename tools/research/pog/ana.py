import numpy as np, wave, sys, subprocess, os, json
from numpy.lib.stride_tricks import sliding_window_view
REC=sys.argv[1]; W=sys.argv[2]; fs=44100
def rd(f):
    w=wave.open(f); a=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').astype(np.float32)/32768; return a
def env(x,n=441): return np.sqrt(np.convolve(x*x,np.ones(n)/n,'same')+1e-12)
def align(dry,y):
    a=env(dry)[::44]; b=env(y)[::44]; best=(-1,0)
    for lag in range(0,120):   # up to ~120 ms (44-sample steps)
        m=min(len(a),len(b)-lag); c=np.corrcoef(a[:m],b[lag:lag+m])[0,1]
        if c>best[0]: best=(c,lag)
    L=best[1]*44; return y[L:L+len(dry)] if len(y)>=L+len(dry) else np.pad(y[L:],(0,L+len(dry)-len(y))), L/fs*1000
def stft(x,n=4096,h=1024):
    w=np.hanning(n); fr=sliding_window_view(np.pad(x,(0,n)),n)[::h]*w; return np.abs(np.fft.rfft(fr,axis=1))**2
def metrics(dry,y):
    D=stft(dry); Y=stft(y); m=min(len(D),len(Y)); D,Y=D[:m],Y[:m]; nb=D.shape[1]; df=fs/4096
    eI=eO=eJ=eT=0
    for t in range(m):
        d=D[t]
        if d.max()<1e-6: continue
        pk=np.where((d[1:-1]>d[:-2])&(d[1:-1]>d[2:])&(d[1:-1]>d.max()*1e-4))[0]+1
        pk=pk[np.argsort(d[pk])[::-1][:14]]; pk=pk[(pk*df>60)&(pk*df<5000)]
        if len(pk)==0: continue
        O=np.zeros(nb,bool); P=np.zeros(nb,bool)
        for k in pk:
            for o in (-2,-1,0,1,2):
                if 0<=k+o<nb: P[k+o]=True
                if 0<=2*k+o<nb: O[2*k+o]=True
        I=P&~O; y_=Y[t]
        eI+=y_[I].sum(); eO+=y_[O].sum(); eJ+=y_[~(O|P)].sum(); eT+=y_.sum()
    ir=10*np.log10(eI/eO+1e-12); junk=10*np.log10(eJ/eT+1e-12)
    # spectral envelope: octave bands
    S_=Y.mean(0); f=np.arange(nb)*df; bands=[63,125,250,500,1000,2000,4000,8000]
    be=[S_[(f>=b/np.sqrt(2))&(f<b*np.sqrt(2))].sum() for b in bands]; be=10*np.log10(np.array(be)/sum(be)+1e-12)
    cen=(S_*f).sum()/S_.sum()
    # roughness proxy: envelope modulation 20-150 Hz in 1/3-octave bands 250..4k
    R=[]
    for fc in [250,400,630,1000,1600,2500,4000]:
        lo,hi=fc/1.12,fc*1.12; X=np.fft.rfft(y); ff=np.fft.rfftfreq(len(y),1/fs); Xb=X*((ff>=lo)&(ff<hi)); band=np.fft.irfft(Xb,len(y))
        e=np.abs(band); e=np.convolve(e,np.ones(44)/44,'same')[::44]   # ~1 kHz envelope
        E=np.abs(np.fft.rfft(e-e.mean()))**2; fm=np.fft.rfftfreq(len(e),44/fs)
        R.append(E[(fm>20)&(fm<150)].sum()/(E[(fm>0.5)&(fm<20)].sum()+1e-12))
    rough=10*np.log10(np.mean(R))
    return dict(IR=ir,junk=junk,cent=cen,bands=be.round(1).tolist(),rough=rough)
def attack(dry,y):
    e=env(dry,220); on=np.where((e[441:]>3*e[:-441])&(e[441:]>0.02))[0]+441
    ons=[];last=-fs
    for o in on:
        if o-last>fs//4: ons.append(o); last=o
    P=[];H=[]
    for o in ons[:60]:
        a=y[o:o+441]; s=y[o+2205:o+4410]
        if len(s)<10: continue
        P.append(10*np.log10((a**2).mean()/((s**2).mean()+1e-12)+1e-12))
        A=np.abs(np.fft.rfft(a*np.hanning(len(a))))**2; ff=np.fft.rfftfreq(len(a),1/fs); H.append(A[ff>4000].sum()/A.sum())
    return np.mean(P), 10*np.log10(np.mean(H)+1e-12)
out={}
names=sys.argv[3].split(',')
for piece in ['transients','whereIsMyMind','sufferLittleChildren','thankYouFLMBeMiceElfAgin']:
    dry=rd(f'{REC}/{piece}.wav')
    for nm in names:
        if nm.startswith('op:'):
            tag=nm[3:]; y=np.fromfile(f'{W}/{piece}_{tag}.raw',dtype=np.float32)
        else:
            fn={'micro':'_microPog','pog':'_bigPog','ps2':'_PS2_ERBFB_QScale=6_IOBlock=16'}[nm]; y=rd(f'{REC}/{piece}{fn}.wav')
        y,lat=align(dry,y); y=y/ (np.sqrt((y**2).mean())+1e-12)*0.1
        m=metrics(dry,y); pa,ph=attack(dry,y); m.update(lat=lat,punch=pa,atkHF=ph); out[(piece,nm)]=m
        print(f"{piece[:12]:12} {nm:10} lat {lat:5.1f}ms IR {m['IR']:6.1f} junk {m['junk']:6.1f} rough {m['rough']:6.1f} cent {m['cent']:6.0f} punch {pa:5.1f} atkHF {ph:6.1f} bands {m['bands']}",flush=True)
