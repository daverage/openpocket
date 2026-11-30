import numpy as np, subprocess, sys, os
S=sys.argv[1]; fs=44100; env=dict(os.environ); env['POG']=sys.argv[2]; ch=sys.argv[3]
res=[]
for f0 in (110,220,440,880):
    t=np.arange(fs*2)/fs; (0.3*np.sin(2*np.pi*f0*t)).astype(np.float32).tofile(f'{S}/s.raw')
    subprocess.run([f'{S}/hqraw',f'{S}/s.raw',f'{S}/so.raw','8','0','0','100','0',ch],env=env,check=True)
    y=np.fromfile(f'{S}/so.raw',dtype=np.float32)[fs//2:]; X=np.abs(np.fft.rfft(y*np.hanning(len(y)))); fr=np.fft.rfftfreq(len(y),1/fs)
    def lv(f): i=np.argmin(abs(fr-f)); return X[max(i-3,0):i+4].max()
    o=lv(2*f0); res.append((f0,[round(20*np.log10(lv(k*f0)/o+1e-12),1) for k in (1,3,4,5,6)]))
print(sys.argv[2] or 'default', 'CHAR',ch, ' '.join(f'{f}Hz {v}' for f,v in res))
