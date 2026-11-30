import numpy as np,subprocess,sys,os
B=sys.argv[1]; T=sys.argv[2] if len(sys.argv)>2 else '8'; fs=44100; W=os.path.dirname(B)
def run(x,p,env=None):
    x.astype(np.float32).tofile(W+'/i.raw'); subprocess.run([B,W+'/i.raw',W+'/o.raw',T,*map(str,p)],check=True,env={**os.environ,**(env or {})}); return np.fromfile(W+'/o.raw',dtype=np.float32)
t=np.arange(int(fs*2.5))/fs
def spec(y): y=y[fs//2:]; X=np.abs(np.fft.rfft(y*np.hanning(len(y))))**2; return X,np.fft.rfftfreq(len(y),1/fs)
def pluck(f0,n=1.2,a=0.3):
    k=np.arange(int(fs*n)); x=np.zeros(int(fs*(n+0.3))); s=np.zeros(len(k))
    for h in range(1,12): s+=np.sin(2*np.pi*f0*h*k/fs)/h**1.2
    x[2205:2205+len(k)]=a*s/np.abs(s).max()*np.exp(-2.5*k/fs); return x
C=sys.argv[3] if len(sys.argv)>3 else '100'
V={'+1':[0,0,100,0,C],'+2':[0,0,0,100,C]} if T=='8' else {'+1':[0,0,100,100,0]}
res={}
for v,p in V.items():
    mul=2 if v=='+1' else 4; row=[]
    for f1,f2 in [(220,261.63),(220,277.18),(220,329.63),(82.41,110),(82.41,123.47)]:
        x=0.2*np.sin(2*np.pi*f1*t)+0.2*np.sin(2*np.pi*f2*t); X,f=spec(run(x,p)); m=np.zeros_like(X,bool)
        for fa in (f1,f2):
            for k in range(1,60): m|=abs(f-mul*k*fa)<4; m|=abs(f-k*fa)<4
        row.append(10*np.log10(X[~m].sum()/X.sum()))
    # build-up: time to half of the 80-200 ms level, E2 and G3
    bt=[]
    for f0 in (82.41,196):
        y=run(pluck(f0),p); e=np.convolve(np.abs(y),np.ones(44)/44,'same'); ref=e[2205+3528:2205+8820].mean(); bt.append((np.argmax(e>0.5*ref)-2205)/fs*1000)
    # decay junk: note decays 60 dB over 3 s with -75 dB noise; off-series energy in 1.5..3 s, and HF spikes
    k=np.arange(int(fs*3.5)); rng=np.random.default_rng(1); f0=110
    x=0.3*np.exp(-np.log(1000)/3*k/fs)*np.sin(2*np.pi*f0*k/fs)+0.3*10**(-75/20)*rng.standard_normal(len(k))
    y=run(x,p); seg=y[int(fs*1.5):int(fs*3)]; X=np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/fs)
    m=np.zeros_like(X,bool)
    for kk in range(1,80): m|=abs(f-kk*f0)<6
    junk=10*np.log10(X[~m].sum()/X.sum())
    d=np.diff(y[int(fs*0.5):int(fs*3)]); env=np.convolve(np.abs(d),np.ones(441)/441,'same')+1e-9; clicks=int((np.abs(d)>8*env).sum())
    # level on an A major chord against the input
    x=pluck(110)+pluck(138.59)*0.8+pluck(164.81)*0.8; y=run(x,p); lvl=20*np.log10(np.sqrt((y**2).mean())/np.sqrt((x**2).mean())); pk=np.abs(y).max()
    res[v]=row+bt+[junk,clicks,lvl,pk]
print('voice  IMD: m3    M3    5th  E2A2  E2B2 | half-lvl ms E2  G3 | decay junk dB clicks | chord dB  peak')
for v,r in res.items(): print(f'{v:5} '+' '.join(f'{a:5.1f}' for a in r[:5])+f' | {r[5]:6.1f} {r[6]:5.1f} | {r[7]:6.1f} {r[8]:5d} | {r[9]:6.1f} {r[10]:5.2f}')
