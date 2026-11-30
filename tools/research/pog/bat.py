import numpy as np,subprocess,sys; S=sys.argv[1]; fs=44100
def run(x,args,c):
    x.astype(np.float32).tofile(f'{S}/b.raw'); subprocess.run([f'{S}/hqraw',f'{S}/b.raw',f'{S}/bo.raw','8',*args,'0',str(c)],check=True); return np.fromfile(f'{S}/bo.raw',dtype=np.float32)
t=np.arange(int(fs*2.5))/fs
def spec(y): y=y[fs//2:]; X=np.abs(np.fft.rfft(y*np.hanning(len(y))))**2; return X,np.fft.rfftfreq(len(y),1/fs)
print('== two tones, +1 only: energy off the octave series (2k f1, 2k f2) and off the input series (k f1, k f2), dB of total')
for nm,f2 in [('semitone',233.08),('minor 3rd',261.63),('major 3rd',277.18),('fifth',329.63),('octave',440.0)]:
  x=0.2*np.sin(2*np.pi*220*t)+0.2*np.sin(2*np.pi*f2*t); r=[]
  for c in (0,100):
    X,f=spec(run(x,['0','0','100'],c)); oct=np.zeros_like(X,bool); inp=np.zeros_like(X,bool)
    for fa in (220,f2):
      for k in range(1,40):
        oct|=abs(f-2*k*fa)<4; inp|=abs(f-k*fa)<4
    T=X.sum(); r.append((10*np.log10(X[~(oct|inp)].sum()/T),10*np.log10(X[inp&~oct].sum()/T+1e-20)))
  print(f'  {nm:10} IMD clean {r[0][0]:6.1f}  POG {r[1][0]:6.1f} | input-series clean {r[0][1]:6.1f} POG {r[1][1]:6.1f}')
print('== pitch: the octave peak of a sine (Hz), clean / POG')
for f0 in (82.41,196.0,440.0,987.8):
  x=0.3*np.sin(2*np.pi*f0*t); o=[]
  for c in (0,100):
    X,f=spec(run(x,['0','0','100'],c)); m=(f>1.8*f0)&(f<2.2*f0); i=np.argmax(X*m); a,b,cc=np.log(X[i-1:i+2]+1e-30); p=0.5*(a-cc)/(a-2*b+cc); o.append((i+p)*(f[1]-f[0]))
  print(f'  {f0:7.2f} -> clean {o[0]:8.2f}  POG {o[1]:8.2f}  (ideal {2*f0:8.2f}; cents {1200*np.log2(o[1]/(2*f0)):+.2f})')
print('== latency: onset of a plucked note, first sample over -40 dB of its peak (ms), clean / POG, +1 and -1')
n=np.zeros(int(fs*1.5)); k=np.arange(int(fs*1.2)); 
for f0 in (82.41,196.0,659.3):
  x=n.copy(); x[2205:2205+len(k)]=0.3*np.exp(-3*k/fs)*np.sign(np.sin(2*np.pi*f0*k/fs))*np.minimum(1,k/20)
  for args,nm in ((['0','0','100'],'+1'),(['0','100','0'],'-1')):
    o=[]
    for c in (0,100):
      y=run(x,args,c); e=np.abs(y); th=e.max()*0.01; o.append((np.argmax(e>th)-2205)/fs*1000)
    print(f'  {f0:6.1f} Hz {nm}: clean {o[0]:5.2f} ms  POG {o[1]:5.2f} ms')
print('== aliasing: high sine, +1, energy away from k x f (dB of total)')
for f0 in (3000,6000,9000):
  x=0.2*np.sin(2*np.pi*f0*t); o=[]
  for c in (0,100):
    X,f=spec(run(x,['0','0','100'],c)); h=np.zeros_like(X,bool)
    for kk in range(1,10): h|=abs(f-kk*f0)<6
    o.append(10*np.log10(X[~h].sum()/(X.sum()+1e-30)+1e-30))
  print(f'  {f0} Hz: clean {o[0]:6.1f}  POG {o[1]:6.1f}')
print('== low level: a note decaying 60 dB, then silence: the tail 0.5 s after the input stops (dB re the peak), all voices 100')
k=np.arange(int(fs*4)); x=0.3*np.exp(-np.log(1000)/3*k/fs)*np.sin(2*np.pi*110*k/fs); x[int(fs*3):]=0; x=np.concatenate([x,np.zeros(fs)])
for c in (0,100):
  y=run(x,['0','100','100'],c); pk=np.abs(y).max(); tail=np.abs(y[int(fs*3.5):]).max(); q=np.abs(y[int(fs*2.5):int(fs*3)]).max()
  print(f'  CHAR {c:3}: last 0.5 s of the note {20*np.log10(q/pk):6.1f} dB, after it stopped {20*np.log10(tail/pk+1e-12):7.1f} dB')
