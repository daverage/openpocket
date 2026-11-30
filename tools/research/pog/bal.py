import numpy as np,subprocess,sys,os
fs=44100; t=np.arange(int(fs*2.5))/fs
def run(B,x,p):
    W=os.path.dirname(B); x.astype(np.float32).tofile(W+'/i.raw'); subprocess.run([B,W+'/i.raw',W+'/o.raw','8',*map(str,p)],check=True); return np.fromfile(W+'/o.raw',dtype=np.float32)
def lv(y,f0):
    y=y[fs//2:]; X=np.abs(np.fft.rfft(y*np.hanning(len(y))))**2; f=np.fft.rfftfreq(len(y),1/fs); return 10*np.log10(X[abs(f-f0)<3].sum()+1e-20)
cases=[('E2 loud+G#2 -12',[(82.41,0.3),(103.83,0.075)]),('A2+C#3 -12',[(110,0.3),(138.59,0.075)]),('A3 + B3 -12 (2nd)',[(220,0.3),(246.94,0.075)]),('G3 alone',[(196,0.3)])]
Bs=sys.argv[1:]
for nm,tones in cases:
    x=sum(a*np.sin(2*np.pi*f*t) for f,a in tones)
    out=[]
    for B in Bs:
        y1=run(B,x,[0,0,100,0,50]); y2=run(B,x,[0,0,0,100,50])
        out.append(' '.join(f'{lv(y1,2*f):6.1f}/{lv(y2,4*f):6.1f}' for f,a in tones))
    print(f'{nm:18}', ' || '.join(out))
