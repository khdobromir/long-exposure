#!/usr/bin/env python3
"""Original procedural Foley. No samples, external data, or music in this bank.

Python 3 + NumPy/SciPy + FFmpeg with libvorbis. All loops are circular
synthesis, not abrupt cuts from recordings. Build offline, ship audio files.
"""
from __future__ import annotations

import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from scipy import fft, signal
from scipy.io import wavfile

SR = 32000
TWO_PI = 2*np.pi
ROOT = Path(__file__).resolve().parents[2] / "assets/audio"


def rng(name):
    seed = int.from_bytes(hashlib.blake2b(name.encode(), digest_size=8).digest(), "little")
    return np.random.default_rng(seed)


def clock(seconds):
    return np.arange(round(seconds*SR), dtype=np.float32)/SR


def band(r, n, low, high, slope=2.0):
    """Circular filtered noise, with zero DC and natural stereo coherence added later."""
    freqs = fft.rfftfreq(n, 1/SR)
    response = (1/(1+(low/np.maximum(freqs,.01))**(slope*2)) *
                1/(1+(freqs/high)**(slope*2)))**.5
    response[0]=0
    x = fft.irfft(fft.rfft(r.standard_normal(n,dtype=np.float32)) * response.astype(np.float32), n)
    return x/max(1e-8,float(np.std(x)))


def panorama(r, n, lo, hi, width=.33, slope=2):
    core=band(r,n,lo,hi,slope)
    side=band(r,n,lo,hi,slope)
    return np.stack((core+width*side,core-width*side),axis=1).astype(np.float32)


def motion(r,t,cycles,depth):
    x=np.ones(len(t),dtype=np.float32)
    for k in cycles:
        x += depth/len(cycles)*np.sin(TWO_PI*k*t/(len(t)/SR)+r.uniform(0,TWO_PI))
    return np.maximum(x,.03)


def pan(p):
    p=np.clip(p,-1.,1.)
    # Equal power - no negative interchannel phase.
    angle=(p+1)*np.pi/4
    return np.array([np.cos(angle),np.sin(angle)],dtype=np.float32)


def wrap_add(dst,wave,at,level=1.,p=0.):
    at=int(at)%len(dst)
    a=np.asarray(wave,dtype=np.float32)
    if a.ndim==1:a=a[:,None]*pan(p)
    cursor=0
    while cursor < len(a):
        n=min(len(a)-cursor,len(dst)-at)
        dst[at:at+n] += a[cursor:cursor+n]*level
        cursor+=n;at=0


def pulse(t,attack,decay):
    return np.minimum(1,t/max(.0001,attack))*np.exp(-t/decay)


def knock(t,f,decay,attack=.002,slide=0.):
    phase=f*t + slide*f*.03*(-np.expm1(-t/.03))
    return np.sin(TWO_PI*phase)*pulse(t,attack,decay)


def burst(r,seconds,lo,hi,attack,decay):
    t=clock(seconds)
    return band(r,len(t),lo,hi)*pulse(t,attack,decay)


def loop_impact(r, wave, n, count, level, sparsity=1.):
    """Circular convolution of independently panned impulses with a tiny contact response."""
    times=r.integers(0,n,size=count)
    heavy=r.random(count)**sparsity*level
    spectrum=fft.rfft(np.pad(wave,(0,n-len(wave))).astype(np.float32))
    out=np.zeros((n,2),dtype=np.float32)
    angles=r.uniform(.10,1.47,count)
    for i, g in enumerate((np.cos(angles),np.sin(angles))):
        events=np.zeros(n,dtype=np.float32)
        np.add.at(events,times,(heavy*g).astype(np.float32))
        out[:,i]=fft.irfft(spectrum*fft.rfft(events),n)
    return out


def wave_bed(name,sec):
    r=rng(name);t=clock(sec);n=len(t)
    a=panorama(r,n,44,340,.21)*(.030 if name!="wind" else .049)
    if name=="wind":
        low=panorama(r,n,45,250,.27)
        gust=panorama(r,n,210,1060,.39)*motion(r,t,(3,6,9,13),.79)[:,None]
        high=panorama(r,n,800,2300,.46)*motion(r,t,(5,11,15),.88)[:,None]
        x=(low*.046+gust*.042+high*.006)*motion(r,t,(1,2,7),.68)[:,None]
    elif name=="surf":
        # Overlapping calm channel swells, not open ocean breakers. Foam follows the swell.
        swell=motion(r,t,(5,8,11),.73)
        delay=round(SR*.57)
        foam=np.maximum(.09,np.roll(swell,delay))**1.7
        low=panorama(r,n,54,220,.25)*swell[:,None]
        fizz=panorama(r,n,460,3400,.56)*foam[:,None]
        wash=panorama(r,n,170,720,.44)*motion(r,t,(3,6,13),.74)[:,None]
        x=low*.076+wash*.038+fizz*.033
        for at in (3.4,8.9,17.1,29.3,36.4,44.1):
            b=clock(1.7);sw=band(r,len(b),400,2600)*np.sin(np.pi*b/1.7)**2
            wrap_add(x,sw,round(at*SR),.013,r.uniform(-.6,.6))
    elif name=="rain":
        # Dense small droplets hit pavement. Impulse responses have different
        # dampings; motion turns a shower into a passing wall of droplets.
        x=panorama(r,n,500,6800,.48)*.055
        for j in range(5):
            f=(1300,1800,2510,3460,4950)[j]
            b=clock(.026+.004*j)
            kernel=knock(b,f,.0034+.001*j,slide=.12) + .42*band(r,len(b),1900,9300)*pulse(b,.0008,.003)
            x+=loop_impact(r,kernel,n,int(sec*(75+34*j)),.055,.7)
        x*=motion(r,t,(1,3,7,14),.48)[:,None]
    elif name=="roof_rain":
        # A shallow roof/canopy, lower than pavement; downspout drips are spaced.
        x=panorama(r,n,180,1850,.29)*.024
        for j in range(4):
            b=clock(.052)
            kernel=.68*knock(b,470+j*147,.009,.001,.04)+.24*knock(b,1350+j*331,.005)+.35*band(r,len(b),470,3400)*pulse(b,.001,.005)
            x+=loop_impact(r,kernel,n,int(sec*(13+j*8)),.10,1.2)
        for k in range(round(sec*1.6)):
            b=clock(.14)
            drop=knock(b,r.uniform(660,1190),.021,.001,slide=.8)
            wrap_add(x,drop,int(r.uniform(0,n)),r.uniform(.022,.061),r.uniform(-.65,.65))
        x*=motion(r,t,(2,6,9),.43)[:,None]
    elif name=="leaves":
        x=panorama(r,n,430,2100,.57)*.020*motion(r,t,(3,4,11),.8)[:,None]
        for j in range(30):
            b=clock(r.uniform(.32,1.2));gate=np.sin(np.pi*np.arange(len(b))/len(b))**2
            wave=band(r,len(b),1000,6200)*gate*motion(r,b,(3,7),.7)
            wrap_add(x,wave,int(r.uniform(0,n)),r.uniform(.008,.025),r.uniform(-.95,.95))
    elif name=="alley":
        # Far-away ventilators and indistinct human-scale motion. No intelligible
        # voices, faux announced train departures, or imaginary cars.
        x=panorama(r,n,58,420,.15)*.042*motion(r,t,(1,2,4,11),.50)[:,None]
        x+=panorama(r,n,350,930,.5)*.009*motion(r,t,(2,7),.72)[:,None]
        for j in range(13):
            b=clock(r.uniform(.28,.92))
            faint=band(r,len(b),90,580)*np.sin(np.pi*np.arange(len(b))/len(b))**2
            wrap_add(x,faint,int(r.uniform(0,n)),r.uniform(.015,.039),r.uniform(-.6,.6))
        for at in (6.2,21.5,35.):
            b=clock(.42)
            # Quiet latch/drag heard around the corner, detached from musical pitches.
            wave=knock(b,r.uniform(141,283),.047)+.21*band(r,len(b),200,1600)*pulse(b,.006,.058)
            wrap_add(x,wave,round(at*SR),.032,r.uniform(-.7,.7))
    else:
        raise ValueError(name)
    return x


def insects(name,sec):
    r=rng(name);t=clock(sec);n=len(t)
    x=panorama(r,n,1800,4200,.23)*.0018
    for colony in range(5 if name=="cicadas" else 7):
        frequency=r.uniform(3510,4820) if name=="cicadas" else r.uniform(2400,3700)
        gap=r.uniform(.6,1.75) if name=="cicadas" else r.uniform(2.1,5.2)
        pos=r.uniform(-.85,.85)
        at=r.uniform(0,sec)
        for j in range(int(sec/gap)):
            if name=="cicadas":
                d=r.uniform(.26,.65); b=clock(d)
                gate=np.sin(np.pi*np.linspace(0,1,len(b)))**.9
                vib=frequency*(b+.012*np.sin(TWO_PI*8*b)/(TWO_PI*8))
                chatter=(.50+.50*np.sin(TWO_PI*r.uniform(52,74)*b))**3
                wing=np.sin(TWO_PI*vib)*chatter*gate
                wing+=.28*band(r,len(b),2750,5400)*gate*chatter
                wrap_add(x,wing,round(at*SR),r.uniform(.015,.055),pos)
            else:
                d=r.uniform(.09,.18); b=clock(d)
                gate=np.sin(np.pi*np.linspace(0,1,len(b)))**2
                chirp=np.sin(TWO_PI*(frequency*b+170*b*b))*gate
                repeats=int(r.integers(2,5))
                for k in range(repeats):
                    wrap_add(x,chirp,round((at+k*(d+.075))*SR),r.uniform(.010,.036),pos)
            at+=gap*r.uniform(.65,1.75)
    return x


def transit(name,sec):
    r=rng(name);t=clock(sec);n=len(t)
    if name=="tram" or name=="train":
        # Wheel/rail friction, rolling joint knocks, inverter/motor and cabin resonance.
        x=.07*panorama(r,n,63,520,.18)*motion(r,t,(3,7,12),.36)[:,None]
        x+=.024*panorama(r,n,580,1640,.22)*motion(r,t,(6,11),.43)[:,None]
        # Wheel motors are phase-closed integer cycles; no sampled train.
        for f,level in [(93.,.058),(147.,.024),(325.,.013),(492.,.005)]:
            cycles=round(f*sec)
            hum=np.sin(TWO_PI*cycles*t/sec + .15*np.sin(TWO_PI*7*t/sec))
            x+=hum[:,None]*motion(r,t,(2,9),.40)[:,None]*level*np.ones((1,2),np.float32)
        for j in range(round(sec*1.35)):
            b=clock(.25);kt=.55*knock(b,112,.038)+.29*knock(b,218,.019)+.21*band(r,len(b),240,1600)*pulse(b,.003,.026)
            at=(j/(round(sec*1.35)))*sec + r.uniform(-.023,.023)
            wrap_add(x,kt,round(SR*at),r.uniform(.12,.19),r.uniform(-.13,.13))
    elif name=="ferry":
        # Four-stroke marine engine, distant water pulse and wake.
        engine=np.zeros(n,dtype=np.float32)
        for f,a in [(42,.048),(84,.044),(126,.034),(168,.017),(212,.009),(264,.006)]:
            cycles=round(f*sec);engine+=a*np.sin(TWO_PI*cycles*t/sec+r.uniform(0,TWO_PI))
        rev=(.66+.34*np.sin(TWO_PI*round(10.2*sec)*t/sec))*.94
        x=engine[:,None]*rev[:,None]*np.ones((1,2),np.float32)
        x+=.039*panorama(r,n,42,270,.22)*motion(r,t,(2,5,9),.33)[:,None]
        x+=.025*panorama(r,n,260,2800,.45)*motion(r,t,(4,9),.6)[:,None]
    else:
        x=panorama(r,n,45,650,.16)*.064
        x+=panorama(r,n,570,1900,.31)*.018
    return x


def footsteps(name,variant):
    r=rng(name+str(variant))
    durations={"asphalt":.23,"stone":.26,"soil":.31,"timber":.30,"wet":.27,"walker":.22}
    t=clock(durations[name]);x=np.zeros(len(t),np.float32)
    f=r.uniform(78,116)
    # Compliance of the sole gives a low heel followed by a cloth/forefoot brush.
    x += .40*knock(t,f,.033,.004,slide=.09)
    x += .095*knock(t,f*1.88,.027,.002)
    settings={"asphalt":(180,1120,.16,.020),"stone":(410,3200,.24,.013),
              "soil":(270,4600,.30,.043),"timber":(180,1600,.13,.025),
              "wet":(600,6500,.27,.030),"walker":(180,1680,.15,.016)}
    lo,hi,amp,tau=settings[name]
    x += amp*band(r,len(t),lo,hi)*pulse(t,.002,tau)
    x += .067*band(r,len(t),400,2200)*pulse(np.maximum(0,t-.039),.012,.022)*(t>.039)
    if name=="stone":
        x += .14*knock(t,r.uniform(479,638),.016,.002)
    if name=="timber":
        x+=.25*knock(t,r.uniform(135,184),.065,.003)
        x+=.075*knock(t,r.uniform(282,374),.047,.003)
    if name in ("soil","wet"):
        for j in range(16 if name=="soil" else 7):
            at=int(r.uniform(.003,.101)*SR)
            b=t[:round(SR*(.03 if name=="soil" else .06))]
            wave=band(r,len(b),1100,5300)*pulse(b,.0008,r.uniform(.004,.011))
            if name=="wet":wave+=knock(b,r.uniform(810,1560),.011,.001,slide=.65)
            x[at:at+len(b)]+=wave*r.uniform(.015,.074)
    x *= np.minimum(1,t/.0015)*np.minimum(1,(t[-1]-t)/.014)
    return x


def shutter(close):
    r=rng("camera_"+str(close));t=clock(.16 if close else .20);x=np.zeros(len(t),np.float32)
    # Small mechanical contacts, followed by cloth/rubber damping.
    for at,f,level in ([(0,490,.45),(.016,1120,.16),(.049,760,.30)] if close
                       else [(0,390,.46),(.009,820,.20),(.031,610,.24),(.078,1080,.13)]):
        b=clock(.075);wave=knock(b,f,.009,.001)+.49*band(r,len(b),1300,7100)*pulse(b,.0006,.0048)
        start=round(at*SR)
        x[start:start+len(b)]+=wave*level
    x*=np.minimum(1,t/.001)*np.minimum(1,(t[-1]-t)/.009)
    return x


def level(x,peak):
    x=x-np.mean(x,axis=0)
    # Uniform scaling and a very gentle rounded peak. Dynamic gaps remain.
    gain=peak/max(1e-8,float(np.max(np.abs(x))))
    return (np.tanh(x*gain*1.045)/np.tanh(peak*1.045)*peak).astype(np.float32)


def write(name,x):
    path=ROOT/name;path.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent,suffix=".tmp",delete=False) as handle:
        temp=handle.name
    try:
        if path.suffix==".wav":
            wavfile.write(temp,SR,np.rint(x*32767).astype("<i2"))
        else:
            subprocess.run(["ffmpeg","-v","error","-y","-f","f32le","-ar",str(SR),"-ac","2",
               "-i","pipe:0","-c:a","libvorbis","-flags:a","+bitexact","-fflags","+bitexact",
               "-serial_offset","71","-q:a","4","-f","ogg",temp],input=x.astype("<f4").tobytes(),check=True)
        os.chmod(temp,0o644);os.replace(temp,path)
    finally:
        if os.path.exists(temp):os.unlink(temp)


BEDS = {"wind":43,"surf":47,"rain":53,"roof_rain":41,"leaves":37,"alley":59,
        "cicadas":31,"crickets":47,"tram":13,"ferry":17,"train":13,"vehicle":11}
SURFACES = ("asphalt","stone","soil","timber","wet","walker")


def render():
    for name,dur in BEDS.items():
        print("render",name, flush=True)
        if name in ("cicadas","crickets"):x=insects(name,dur)
        elif name in ("tram","ferry","train","vehicle"):x=transit(name,dur)
        else:x=wave_bed(name,dur)
        write("bed/"+name+".ogg",level(x,.59 if name in ("rain","surf","tram","ferry") else .52))
    for name in SURFACES:
        for i in range(6):
            write(f"events/{name}_{i+1:02}.wav",level(footsteps(name,i),.59 if name!="wet" else .51))
    write("events/shutter_open.wav",level(shutter(False),.49))
    write("events/shutter_close.wav",level(shutter(True),.49))


if __name__=="__main__":
    render()
