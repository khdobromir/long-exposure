#!/usr/bin/env python3
"""Check decoded deliverables (not synthesis buffers) and a dense illustrative mix."""
from __future__ import annotations

import hashlib
import json
import math
from pathlib import Path
import subprocess

import numpy as np
from scipy import signal
from scipy.io import wavfile

from render_soundscape import ROOT, SR, BEDS, SURFACES

def db(value):
    return round(20*math.log10(max(1e-10,float(value))),3)


def decode(name):
    p=ROOT/name
    if p.suffix==".wav":
        sr,a=wavfile.read(p)
        assert sr==SR and a.ndim==1 and a.dtype==np.int16,p
        return np.stack((a,a),axis=1).astype(np.float32)/32768
    meta=json.loads(subprocess.check_output(["ffprobe","-v","error","-show_entries",
                                              "stream=codec_name,sample_rate,channels","-of","json",str(p)]))
    stream=meta["streams"]
    assert len(stream)==1 and (stream[0]["codec_name"],stream[0]["sample_rate"],stream[0]["channels"])==("vorbis",str(SR),2),p
    return np.frombuffer(subprocess.check_output(["ffmpeg","-v","error","-xerror","-i",str(p),
                       "-f","f32le","-c:a","pcm_f32le","-"]),"<f4").reshape(-1,2)


def stats(name,a,loop=False):
    assert np.isfinite(a).all() and len(a)>SR*.06,name
    peak=float(np.abs(a).max())
    rms=math.sqrt(np.mean(np.square(a,dtype=np.float64)))
    mono=math.sqrt(np.mean(np.square(a.mean(axis=1),dtype=np.float64)))
    assert .001<rms<.33 and peak<.70 and db(mono/rms)>-4.5,(name,peak,rms,mono)
    truepeak=peak
    for i in range(0,len(a),SR):
        chunk=a[max(0,i-24):min(len(a),i+SR+24)]
        b=signal.resample_poly(chunk,4,1,axis=0)
        s=4*(i-max(0,i-24));e=4*min(SR,len(a)-i)+s
        truepeak=max(truepeak,float(np.abs(b[s:e]).max()))
    assert truepeak<.82,(name,truepeak)
    row={"frames":len(a),"seconds":round(len(a)/SR,4),"peak_dbfs":db(peak),
         "true_peak_dbtp":db(truepeak),"rms_dbfs":db(rms),"mono_loss_db":db(mono/rms),
         "sha256":hashlib.sha256((ROOT/name).read_bytes()).hexdigest()}
    if loop:
        head_tail=np.concatenate((a[-SR//16:],a[:SR//16]),axis=0)
        dif=np.max(np.abs(np.diff(head_tail,axis=0)),axis=1)
        k=SR//16-1
        seam=float(dif[k]);rest=np.concatenate((dif[:k],dif[k+1:]))
        local=float(np.percentile(rest,99))
        # Broadband rainfall naturally has large adjacent-sample differences; this
        # catches an outlier at the loop boundary rather than forbidding any sound.
        assert seam<=max(.030,1.8*local),(name,seam,local)
        row["loop_edge_delta"]=round(seam,6)
        row["local_delta_p99"]=round(local,6)
        if len(a)>SR:
            energy=[np.sqrt(np.mean(a[i:i+SR]**2)) for i in range(0,len(a)-SR+1,SR)]
            row["one_second_dynamic_range_db"]=db(max(energy)/max(1e-8,min(energy)))
    return row


def dense_fixture():
    n=SR*19;out=np.zeros((n,2),np.float32)
    def bed(name,volume,start,pan=0):
        x=decode("bed/"+name+".ogg")
        rep=(n+len(x)-1)//len(x)+1;x=np.tile(x,(rep,1))[int(start*SR):int(start*SR)+n]
        if len(x)<n:x=np.tile(x,(2,1))[:n]
        gain=np.array([1-max(0,pan),1+min(0,pan)])
        out[:]+=x*gain[None,:]*(volume*.85)
    # A severe local shower at the quay, with a near tram and passing ferry,
    # open wind, a few overhead drips and an observer walking on wet pavement.
    bed("wind",.31,7,.2);bed("surf",.39,4,-.46)
    bed("rain",.37,11);bed("roof_rain",.15,3,.14)
    bed("tram",.41,1,.48);bed("ferry",.24,2,-.54)
    bed("alley",.12,3);bed("leaves",.08,1.4)
    for i,t in enumerate(np.arange(.20,18.3,.31)):
        for name,gain in (("asphalt",.37),("wet",.15)):
            x=decode(f"events/{name}_{i%6+1:02}.wav")
            s=int(t*SR);e=min(n,s+len(x));out[s:e]+=x[:e-s]*(gain*.85)
        if i%2==0:
            s=min(n-1,int((t+.15)*SR));x=decode(f"events/walker_{i%6+1:02}.wav")
            e=min(n,s+len(x));out[s:e]+=x[:e-s]*np.array([.76,.32])*(.21*.85)
    raw=float(np.abs(out).max())
    a=np.abs(out)
    d=np.maximum(a-.84,0)
    out=np.sign(out)*np.where(a<=.84,a,.84+.155*d/(d+.155))
    peak=float(np.max(np.abs(out)))
    rms=np.sqrt(np.mean(out**2))
    mono=np.sqrt(np.mean(out.mean(axis=1)**2))
    assert peak<1 and db(mono/rms)>-4.5
    return {"raw_peak_dbfs":db(raw),"safety_peak_dbfs":db(peak),"rms_dbfs":db(rms),
            "mono_rms_dbfs":db(mono),"mono_loss_db":db(mono/rms)}


def main():
    beds={f"bed/{k}.ogg":dur for k,dur in BEDS.items()}
    files={**beds,**{f"events/{k}_{i+1:02}.wav":None for k in SURFACES for i in range(6)},
                  "events/shutter_open.wav":None,"events/shutter_close.wav":None}
    actual={p.relative_to(ROOT).as_posix() for p in ROOT.rglob("*") if p.suffix in (".ogg",".wav")}
    assert actual==set(files),(actual^set(files))
    report={}
    for name,dur in files.items():
        a=decode(name)
        if dur is not None:assert abs(len(a)-SR*dur)<=256,(name,len(a),SR*dur)
        report[name]=stats(name,a,dur is not None)
    all_stats={"schema":1,"sample_rate":SR,"beds":len(beds),"oneshots":len(files)-len(beds),
               "bytes":sum((ROOT/name).stat().st_size for name in files),
               "dense_fixture":dense_fixture(),"files":report}
    output=Path(__file__).with_name("verification.json")
    output.write_text(json.dumps(all_stats,indent=2)+"\n")
    print(json.dumps({k:v for k,v in all_stats.items() if k!="files"},indent=2))

if __name__=="__main__":
    main()
