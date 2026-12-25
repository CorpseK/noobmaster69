r"""F5-TTS voicing tuned to sound like vanilla (settled 2026-12-23).

  f5vanilla.py profile CORPUS OUT [gen_ltas.json]   home PC: reference clips + vanilla statistics per voice type
  f5vanilla.py gen JOBS PROFILE WORK [--limit N] [--batch 10] [--pause S] [--takes N] [--accept D] [--nfe 32] [--overrides O.json] [--only ids.txt]
                                                    any machine, CPU or CUDA: WORK/wav/<voicetype>/<line id>.wav + report.json
Then on the home PC (no GPU needed): wav2fuz.py WORK/wav <build dir> <stage dir>

JOBS is jobs.json from build_esl.py: [line id, plugin, voicetype, name.fuz, text]. Wavs are keyed by line id because the
.fuz names change when lines are added. gen resumes where it stopped and redoes lines whose text changed.
Best of N takes by Whisper WER, then distance to vanilla; a take with distance <= D is accepted at once.
Defaults: GPU 4 takes, no early accept; CPU at most 2 takes, accept 1.5.
O.json: {line id: {"say": respelled text for hard names, "slow": length factor, "ref": named reference in the profile,
        such as an emotion (Fear, Happy, Annoyed, Weary) or a name spoken by the vanilla actor (Windhelm)}}.
Statements are also scored on their last 250 ms: vanilla ends about 3.5 semitones under the line's median pitch.
EQ only cuts above 1.5 kHz: boosting treble made lines sound raspy (listening test 2026-12-25).
Pause between batches: 300 s on a GPU, none on CPU, unless --pause is given.
PROFILE holds vanilla game audio: never commit it.
"""
import argparse,sys,os,json,re,time,shutil,numpy as np,librosa,soundfile as sf
SR=44100
norm=lambda s:re.sub(r"[^a-z0-9' ]"," ",s.lower().replace("-"," ")).split()
def wer(a,b):
    a,b=norm(a),norm(b); d=list(range(len(b)+1))
    for i,x in enumerate(a,1):
        p,d[0]=d[0],i
        for j,y in enumerate(b,1): p,d[j]=d[j],min(d[j]+1,d[j-1]+1,p+(x!=y))
    return d[len(b)]/max(1,len(a))
def feat(x,sr,t):
    y=librosa.resample(x,orig_sr=sr,target_sr=16000); r=librosa.feature.rms(y=y,frame_length=400,hop_length=160)[0]; on=np.where(r>r.max()*0.05)[0]; a,b=on[0],on[-1]+1
    f=librosa.yin(y,fmin=90,fmax=500,sr=16000,frame_length=1024,hop_length=160); m=min(len(f),len(r)); f,q=f[:m],r[:m]; v=12*np.log2(f[(q>q.max()*0.15)&(f<480)&(f>95)]/100)
    mf=librosa.feature.mfcc(y=y,sr=16000,n_mfcc=20,n_fft=400,hop_length=160)[1:,:len(r)][:,r>r.max()*0.1].mean(1)
    pa=r[a:b]<r.max()*0.05; run=c=0
    for z in pa: c=c+1 if z else 0; run=max(run,c)
    return np.array([np.median(v),np.percentile(v,90)-np.percentile(v,10),len(t.split())/((b-a)*0.01),pa.mean(),run*0.01]),mf
def endp(x,sr):
    y=librosa.resample(x,orig_sr=sr,target_sr=16000); f=librosa.pyin(y,fmin=90,fmax=450,sr=16000,frame_length=1024,hop_length=160)[0]; r=librosa.feature.rms(y=y,frame_length=400,hop_length=160)[0][:len(f)]; f=f[:len(r)]
    v=np.where((f==f)&(r>r.max()*.08))[0]
    if len(v)<10: return 0.
    s=12*np.log2(f[v]/100); return float(np.median(s[v>=v[-1]-25])-np.median(s))
def level(x): r=librosa.feature.rms(y=x,frame_length=1100,hop_length=441)[0]; a=r[r>r.max()*.1]; return 20*np.log10(np.sqrt((a**2).mean()))
C=np.geomspace(100,11000,24)
def ltas(x):
    S=(np.abs(librosa.stft(x,n_fft=4096))**2).mean(1); f=librosa.fft_frequencies(sr=SR,n_fft=4096)
    b=np.array([10*np.log10(S[(f>=c/1.15)&(f<c*1.15)].mean()+1e-12) for c in C]); return b-b[(C>200)&(C<4000)].mean()
punct=lambda t:len(re.findall(r"[.!?,;](?=\s)",t)); vec=lambda t:np.array([1,len(t),punct(t)],float)
def post(x,V,eqg):
    r=librosa.feature.rms(y=x,frame_length=882,hop_length=441)[0]; on=np.where(r>r.max()*0.02)[0]; a=max(0,on[0]*441-int(.15*SR)); b=min(len(x),(on[-1]+1)*441+int(.12*SR)); x=x[a:b].copy()
    n=int(.02*SR); x[:n]*=np.linspace(0,1,n); x[-n:]*=np.linspace(1,0,n); x=np.concatenate([np.zeros(int(.08*SR)),x,np.zeros(int(.12*SR))]).astype("float32")
    h=np.clip(V["eq"]-eqg,-6,6); h=np.where(C>1500,np.minimum(h,0),h); g=np.convolve(np.pad(h,1,"edge"),[.25,.5,.25],"valid"); D=librosa.stft(x,n_fft=4096); f=librosa.fft_frequencies(sr=SR,n_fft=4096)
    y=librosa.istft(D*(10**(np.interp(np.log(f+1),np.log(C+1),g)/20))[:,None],length=len(x)); y*=10**((V["lev"]-level(y))/20); return y*min(1,.89/np.abs(y).max())

class Voice:
    def __init__(s,d):
        s.__dict__.update({k:np.array(v) if isinstance(v,list) and k!="refs" else v for k,v in d.items()})
    def dist(s,ft,mf): return float(np.abs((ft-s.mu)/s.sd).mean()+np.sqrt((((mf-s.mm)/s.ms)**2).mean()))

def profile(a):
    gl=json.load(open(a.gen_ltas)) if a.gen_ltas else {}
    for vt in sorted(os.listdir(a.corpus)):
        if not os.path.exists(os.path.join(a.corpus,vt,"manifest.json")): continue
        L=[]; X=[]
        for w,t,e,v,p in json.load(open(os.path.join(a.corpus,vt,"manifest.json"))):
            x,sr=sf.read(w,dtype="float32"); L.append((w,t.strip(),e,len(x)/sr,*feat(x,sr,t)))
            if len(X)<80: X.append(librosa.resample(x,orig_sr=sr,target_sr=SR) if sr!=SR else x)
        co=np.linalg.lstsq(np.array([vec(l[1]) for l in L]),np.array([len(l[1].split())/l[4][2] for l in L]),rcond=None)[0]
        N=[l for l in L if l[2]=="Neutral"]; F=np.array([l[4] for l in N]); M=np.array([l[5] for l in L])
        d=dict(co=co.tolist(),mu=F.mean(0).tolist(),sd=F.std(0).tolist(),mm=M.mean(0).tolist(),ms=M.std(0).tolist(),
               eq=np.mean([ltas(x) for x in X],0).tolist(),lev=float(np.median([level(x) for x in X])),gen_ltas=gl.get(vt))
        V=Voice({**d,"refs":[]}); c=[l for l in N if 4.5<=l[3]<=10 and not re.search(r"\.\.\.|--",l[1])]
        o=os.path.join(a.out,vt); os.makedirs(o,exist_ok=True); d["refs"]=[]
        for k,l in enumerate(sorted(c,key=lambda l:V.dist(l[4],l[5]))[:2]):
            shutil.copy2(l[0],os.path.join(o,"ref%d.wav"%k)); d["refs"].append(["ref%d.wav"%k,l[1],l[3]])
        json.dump(d,open(os.path.join(o,"voice.json"),"w",encoding="utf-8")); print(vt,[r[1] for r in d["refs"]])

def gen(a):
    import torch
    from f5_tts.api import F5TTS
    from transformers import pipeline
    cuda=torch.cuda.is_available(); pause=a.pause if a.pause is not None else (300 if cuda else 0)
    takes=a.takes or (4 if cuda else 2); accept=a.accept if a.accept is not None else (0 if cuda else 1.5)
    out=os.path.join(a.work,"wav"); tmp=os.path.join(a.work,"takes"); os.makedirs(out,exist_ok=True); os.makedirs(tmp,exist_ok=True)
    rp=os.path.join(a.work,"report.json"); rep=json.load(open(rp,encoding="utf-8")) if os.path.exists(rp) else {}
    jobs=[j for j in json.load(open(a.jobs,encoding="utf-8")) if not (os.path.exists(os.path.join(out,j[2],j[0]+".wav")) and rep.get(j[0],{}).get("text")==j[4])]
    if a.only: o={l.strip():i for i,l in enumerate(open(a.only,encoding="utf-8")) if l.strip()}; jobs=sorted((j for j in jobs if j[0] in o),key=lambda j:o[j[0]])
    if a.limit: jobs=jobs[:a.limit]
    OV=json.load(open(a.overrides,encoding="utf-8")) if a.overrides else {}
    V={}
    for vt in sorted({j[2] for j in jobs}): V[vt]=Voice(json.load(open(os.path.join(a.profile,vt,"voice.json"),encoding="utf-8")))
    print(len(jobs),"lines to do on","cuda" if cuda else "cpu",flush=True)
    if not jobs: return
    f5=F5TTS(device="cuda" if cuda else "cpu"); asr=pipeline("automatic-speech-recognition",model="openai/whisper-small",device=0 if cuda else -1,torch_dtype=torch.float16 if cuda else torch.float32)
    for n,(id,pl,vt,fn,text) in enumerate(jobs):
        if n and n%a.batch==0 and pause: torch.cuda.empty_cache(); print("== pause %ds after %d lines"%(pause,n),flush=True); time.sleep(pause)
        v=V[vt]; t0=time.time(); o=OV.get(id,{}); say=o.get("say",text); want=float(v.co@vec(text))*getattr(v,"len",1.08)*o.get("slow",1); tk=[]; refs=[v.named[o["ref"]]] if o.get("ref") else v.refs; stmt=text.rstrip()[-1:]=="."
        for seed in (7,42,99,123):
            for k,(rf,rt,rd) in enumerate(refs):
                if len(tk)>=takes or any(q[0]==0 and q[1]<=accept for q in tk): continue
                x,sr,_=f5.infer(ref_file=os.path.join(a.profile,vt,rf),ref_text=rt,gen_text=say,seed=seed,fix_duration=rd+want+0.35,nfe_step=a.nfe,show_info=lambda *z:None); x=np.asarray(x,dtype="float32")
                f=os.path.join(tmp,"%s.r%ds%d.wav"%(id,k,seed)); sf.write(f,x,sr,subtype="FLOAT")
                y=librosa.resample(x,orig_sr=sr,target_sr=16000); h=asr({"raw":y,"sampling_rate":16000},generate_kwargs={"language":"en"})["text"].strip()
                e=min(wer(text,h),wer(say,h)); ft,mf=feat(x,sr,text); ep=endp(x,sr) if stmt else -3.5; tk.append((max(0,e-.1),v.dist(ft,mf)+.35*max(0,ep+3.5),e,h,float(ft[2]),x,sr,ep))
        t=min(tk,key=lambda t:t[:2]); g=v.gen_ltas if v.gen_ltas is not None else np.mean([ltas(librosa.resample(q[5],orig_sr=q[6],target_sr=SR)) for q in tk],0)
        os.makedirs(os.path.join(out,vt),exist_ok=True); sf.write(os.path.join(out,vt,id+".wav"),post(librosa.resample(t[5],orig_sr=t[6],target_sr=SR),{"eq":v.eq,"lev":v.lev},g),SR,subtype="PCM_16")
        rep[id]=dict(text=text,heard=t[3],wer=round(t[2],2),dist=round(t[1],3),wps=round(t[4],2),end=round(t[7],1)); json.dump(rep,open(rp,"w",encoding="utf-8"),indent=0,ensure_ascii=False)
        print("LINE",n+1,id,"wer %.2f dist %.2f w/s %.2f end %+.1f"%(t[2],t[1],t[4],t[7]),"takes %d"%len(tk),"%.0fs"%(time.time()-t0),flush=True)
    print("done",flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter); q=p.add_subparsers(dest="cmd",required=True)
    c=q.add_parser("profile"); c.add_argument("corpus"); c.add_argument("out"); c.add_argument("gen_ltas",nargs="?"); c.set_defaults(f=profile)
    c=q.add_parser("gen"); [c.add_argument(x) for x in ("jobs","profile","work")]; c.add_argument("--limit",type=int); c.add_argument("--batch",type=int,default=10); c.add_argument("--pause",type=int); c.add_argument("--takes",type=int); c.add_argument("--overrides"); c.add_argument("--only"); c.add_argument("--accept",type=float); c.add_argument("--nfe",type=int,default=32); c.set_defaults(f=gen)
    a=p.parse_args(); a.f(a)
