import numpy as np,sys,subprocess,os
S=sys.argv[1]; fs=44100
def run(env,c,p):
    e=dict(os.environ); e['POG']=env; subprocess.run([f'{S}/hqraw',f'{S}/{p}.raw',f'{S}/dn.raw','8','0','100','0','0',str(c)],env=e,check=True)
    return np.fromfile(f'{S}/dn.raw',dtype=np.float32)
for env,c,name in [('',0,'clean -1'),('',100,'EQ only'),('dn_sq=0.3',100,'EQ + shape 0.3'),('dn_sq=0.6',100,'EQ + shape 0.6'),('dn_sq=1.0',100,'EQ + shape 1.0')]:
  out=[]
  for p in ['whereIsMyMind','thankYouFLMBeMiceElfAgin','sufferLittleChildren']:
    y=run(env,c,p); X=np.abs(np.fft.rfft(y))**2; f=np.fft.rfftfreq(len(y),1/fs); T=X[(f>20)&(f<8000)].sum()
    sh=lambda a,b:10*np.log10(X[(f>=a)&(f<b)].sum()/T)
    e=np.sqrt(np.convolve(y*y,np.ones(441)/441,'same'))[::441]; cf=20*np.log10(np.percentile(e,99)/np.median(e[e>1e-4]))
    out.append(f"<60 {sh(20,60):5.1f} 60-150 {sh(60,150):5.1f} 150-500 {sh(150,500):5.1f} 500-2k {sh(500,2000):5.1f} crest {cf:4.1f} rms {10*np.log10((y**2).mean()):5.1f}")
  print(f"{name:20}", ' | '.join(out))
