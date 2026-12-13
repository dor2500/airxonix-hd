# Writes hd/music/party.mp3: an original 80s-style dance loop for the surprise party. Needs numpy and ffmpeg.
import numpy as np, subprocess, os
SR=44100; BPM=116; B=60/BPM; BARS=8; N=int(BARS*4*B*SR); L=np.zeros(N+SR); R=np.zeros(N+SR); rng=np.random.default_rng(5)
f=lambda m:440*2**((m-69)/12)
def env(n,a,d,s,r):
    t=np.arange(n)/SR; e=np.minimum(t/a,1)*(s+(1-s)*np.exp(-t/d)); k=min(int(r*SR),n); e[-k:]*=np.linspace(1,0,k); return e
def saw(fr,n,det=0):
    t=np.arange(n)/SR; o=0
    for k in range(1,24):
        if fr*k>9000: break
        o=o+np.sin(2*np.pi*fr*(1+det)*k*t)/k*np.exp(-k/9)
    return o
def put(beat,x,g,pan=0):
    i=int(beat*B*SR); L[i:i+len(x)]+=(x*g*(1-pan))[:len(L)-i]; R[i:i+len(x)]+=(x*g*(1+pan))[:len(R)-i]
def kick(): t=np.arange(int(.28*SR))/SR; return np.sin(2*np.pi*(48*t+26*(1-np.exp(-t*34))/1.5))*np.exp(-t*11)
def snare(): t=np.arange(int(.26*SR))/SR; return (rng.normal(size=len(t))*.6+np.sin(2*np.pi*190*t)*.6)*np.exp(-t*17)
def hat(o): t=np.arange(int((.2 if o else .05)*SR))/SR; x=rng.normal(size=len(t)); return np.diff(x,prepend=0)*np.exp(-t*(16 if o else 70))
CH=[(57,[57,60,64]),(50,[57,62,65]),(55,[55,59,62]),(52,[55,59,64])]      # Am Dm G Em
TUNE=[(0,76,.5),(.5,79,.5),(1.5,81,.5),(2,79,1),(3.5,76,.5),(4,77,.75),(5,74,.5),(6,69,.5),(6.5,74,1),(8,71,.5),(8.5,74,.5),(9,79,1),(10.5,78,.5),(11,74,.75),(12,76,1.5),(14,71,.5),(14.5,72,.5),(15,74,.75)]
for bar in range(BARS):
    root,ch=CH[bar%4]; b0=bar*4
    for q in range(4):
        put(b0+q,kick(),.85)
        if q&1: put(b0+q,snare(),.36)
        put(b0+q,hat(0),.07,.2); put(b0+q+.5,hat(1),.10,.2)
    for e in range(8):
        n=int(B*.42*SR); put(b0+e*.5,saw(f(root-24+(12 if e&1 else 0)),n)*env(n,.004,.12,.35,.04),.30)
    for b,d in ((0,.4),(.75,.3),(1.5,.8),(2.75,.3),(3.25,.5)):
        n=int(d*B*SR)
        for i,m in enumerate(ch): put(b0+b,(saw(f(m+12),n,.003)+saw(f(m+12),n,-.003))*env(n,.006,.18,.4,.05),.055,(i-1)*.4)
for rep in range(2):
    for b,m,d in TUNE:
        n=int((d+.15)*B*SR); t=np.arange(n)/SR; x=(saw(f(m),n,.002)+np.sin(2*np.pi*f(m+12)*t)*.3)*env(n,.01,.3,.6,.08)
        put(rep*16+b,x,.16,-.1); put(rep*16+b+.75,x,.045,.5)
X=np.stack([L,R],1); X[:SR]+=X[N:N+SR]; X=np.tanh(X[:N]*1.15); X/=abs(X).max()/.89
p=subprocess.Popen(['ffmpeg','-y','-loglevel','error','-f','s16le','-ar',str(SR),'-ac','2','-i','-','-b:a','160k',os.path.join(os.path.dirname(__file__),'..','hd','music','party.mp3')],stdin=subprocess.PIPE); p.communicate((X*32767).astype('<i2').tobytes()); print('ok',N/SR,'s')
