import numpy as np,subprocess,sys,os
fs=44100
def run(B,T,x,p):
    W=os.path.dirname(B); x.astype(np.float32).tofile(W+'/i.raw'); subprocess.run([B,W+'/i.raw',W+'/o.raw',T,*map(str,p)],check=True); return np.fromfile(W+'/o.raw',dtype=np.float32)
def pluck(f0,n=1.5,a=0.3):
    k=np.arange(int(fs*n)); x=np.zeros(int(fs*(n+0.3))); s=sum(np.sin(2*np.pi*f0*h*k/fs)/h**1.2 for h in range(1,12) if f0*h<8000)
    x[2205:2205+len(k)]=a*s/np.abs(s).max()*np.exp(-2.5*k/fs); return x
B=sys.argv[1]; C=sys.argv[2] if len(sys.argv)>2 else '50'
fr=[82.41,110,146.8,196,246.9,329.6,440,659.3,880]
print('note Hz   '+' '.join(f'{f:7.0f}' for f in fr))
for nm,T,p in [('POLY +1','4',[0,0,100,100,0]),('POG +1','8',[0,0,100,0,C]),('POG +2','8',[0,0,0,100,C]),('POG -1','8',[0,100,0,0,C])]:
    o=[]
    for f in fr:
        x=pluck(f); y=run(B,T,x,p); o.append(20*np.log10(np.sqrt((y**2).mean())/np.sqrt((x**2).mean())))
    print(f'{nm:9} '+' '.join(f'{v:7.1f}' for v in o))
