import numpy as np,subprocess,sys,os
fs=44100
def run(B,T,x,p):
    W=os.path.dirname(B); x.astype(np.float32).tofile(W+'/i.raw'); subprocess.run([B,W+'/i.raw',W+'/o.raw',T,*map(str,p)],check=True); return np.fromfile(W+'/o.raw',dtype=np.float32)
def pluck(f0,n=1.5,a=0.3):
    k=np.arange(int(fs*n)); x=np.zeros(int(fs*(n+0.3))); s=sum(np.sin(2*np.pi*f0*h*k/fs)/h**1.2 for h in range(1,12))
    x[2205:2205+len(k)]=a*s/np.abs(s).max()*np.exp(-2.5*k/fs); return x
ins={'Amaj':pluck(110)+0.8*pluck(138.59)+0.8*pluck(164.81),'E2':pluck(82.41),'E4':pluck(329.6),'Gpow':pluck(98)+pluck(146.83)+0.8*pluck(196)}
B=sys.argv[1]
def db(y,x): return 20*np.log10(np.sqrt((y**2).mean())/np.sqrt((x**2).mean()))
print('       '+'  '.join(f'{k:>16}' for k in ins))
rows=[('POLY -1',4,[0,100,0,100,0]),('POLY +1',4,[0,0,100,100,0])]+[(f'POG{c} {v}','8',p) for c in (0,50,100) for v,p in (('-1',[0,100,0,0,c]),('+1',[0,0,100,0,c]),('+2',[0,0,0,100,c]),('all',[50,100,100,100,c]))]
for nm,T,p in rows:
    out=[]
    for k,x in ins.items():
        y=run(B,str(T),x,p); out.append(f'{db(y,x):6.1f} pk{np.abs(y).max():5.2f}')
    print(f'{nm:10}'+'  '.join(f'{o:>16}' for o in out))
