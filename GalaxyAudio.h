#pragma once
#include "Engine.h"
#include <atomic>

namespace galaxy {
constexpr int sampleRate=44100;
constexpr double pi=3.14159265358979323846;
struct Audio {
    std::vector<float> left,right;
    bool loop=true;
    double seconds() const {return static_cast<double>(left.size())/sampleRate;}
};
inline float noise(std::uint32_t& x) {
    x^=x<<13; x^=x>>17; x^=x<<5;
    return static_cast<float>(static_cast<int>(x&65535u)-32768)/32768.0f;
}
struct Partial {
    double sn=0, cs=1, sinStep=0, cosStep=1, amp=0, decay=1;
    double next() {
        double v=sn*amp, n=sn*cosStep+cs*sinStep;
        cs=cs*cosStep-sn*sinStep; sn=n; amp*=decay; return v;
    }
};
inline void addVoice(Audio& out,const Note& note,double beat,int kind,float gain,int voice,
                     std::uint32_t seed,const std::atomic<bool>* cancel) {
    // Damped, inharmonic piano and bell partials, plus a detuned sustained pad.
    static constexpr double ratios[3][7]={
        {1,2.003,3.015,4.04,5.08,6.14,8.35},
        {1,2.01,2.98,4.21,5.43,6.78,8.31},
        {1,1.001,2,2.003,3,4,5}};
    static constexpr double amps[3][7]={
        {1,.53,.29,.16,.09,.045,.02},{1,.35,.46,.23,.15,.07,.035},{.55,.45,.25,.18,.12,.08,.04}};
    int start=static_cast<int>(std::llround(note.beat*beat*sampleRate));
    if(start<0 || start>=static_cast<int>(out.left.size())) return;
    double hold=std::max(.025,note.length*beat);
    double attack=kind==2?.38:kind==1?.005:.0035;
    double release=kind==2?1.4:kind==1?1.8:.72;
    int count=std::min(static_cast<int>(out.left.size())-start,static_cast<int>((hold+release*2.7)*sampleRate));
    double hz=440.0*std::pow(2.0,(note.pitch-69)/12.0);
    double pitchDecay=std::pow(hz/261.63,.19);
    std::array<Partial,7> left{},right{};
    std::uint32_t rng=seed?seed:1;
    for(int j=0;j<7;++j) {
        double decay=kind==0?(1.05+j*.55)*pitchDecay:kind==1?(.62+j*.17)*pitchDecay:.025;
        double detune=kind==2 ? (j%2?1.0028:.9974) : (j%2?1.0006:.9996);
        auto init=[&](Partial& p,double tuning,double phase) {
            double step=2*pi*hz*ratios[kind][j]*tuning/sampleRate;
            p.sn=std::sin(phase); p.cs=std::cos(phase);
            p.sinStep=std::sin(step); p.cosStep=std::cos(step);
            p.amp=amps[kind][j]; p.decay=std::exp(-decay/sampleRate);
        };
        double phase=(noise(rng)+1)*.12;
        init(left[j],1.0,phase); init(right[j],detune,phase+.04);
    }
    double pan=std::clamp(((voice*37)%101/100.0-.5)*.8,-.4,.4);
    double gl=std::sqrt(.5-pan*.5), gr=std::sqrt(.5+pan*.5);
    double amp=gain*(note.velocity/100.0), releaseFactor=std::exp(-1.0/(release*sampleRate));
    double releaseEnv=1, padPhase=voice*.61, hammer=0;
    for(int i=0;i<count;++i) {
        if((i&4095)==0 && cancel && cancel->load()) return;
        double t=static_cast<double>(i)/sampleRate;
        double env=std::min(1.0,t/attack); env=env*env*(3-2*env);
        if(t>hold) {releaseEnv*=releaseFactor; env*=releaseEnv;}
        double l=0,r=0;
        for(int j=0;j<7;++j) {l+=left[j].next(); r+=right[j].next();}
        if(kind==0 && t<.025) {
            hammer+=.3*(noise(rng)-hammer);
            double hit=hammer*.16*(1-t/.025); l+=hit; r+=hit;
        }
        if(kind==2) {
            double drift=.88+.12*std::sin(padPhase+t*2*pi*.31);
            l*=drift; r*=1.76-drift;
        }
        out.left[start+i]+=static_cast<float>(l*env*amp*gl);
        out.right[start+i]+=static_cast<float>(r*env*amp*gr);
    }
}
inline void granulate(Audio& audio,int amount,bool loop,std::uint32_t seed,const std::atomic<bool>* cancel) {
    if(amount<=0 || audio.left.empty()) return;
    size_t n=audio.left.size();
    int grain=static_cast<int>(sampleRate*(.105-.00055*std::clamp(amount,0,100)));
    int hop=std::max(64,grain/4);
    std::vector<float> l(n),r(n),weight(n),window(grain);
    for(int i=0;i<grain;++i) window[i]=static_cast<float>(.5-.5*std::cos(2*pi*i/(grain-1)));
    if(!seed) seed=1;
    auto read=[&](const std::vector<float>& src,double pos) {
        if(loop) {pos=std::fmod(pos,static_cast<double>(n)); if(pos<0) pos+=n;}
        if(pos<0 || pos>=n-1) return 0.0f;
        size_t a=static_cast<size_t>(pos); float f=static_cast<float>(pos-a);
        return src[a]+(src[a+1]-src[a])*f;
    };
    for(int start=-grain;start<static_cast<int>(n);start+=hop) {
        if(cancel && cancel->load()) return;
        double jitter=noise(seed)*grain*(amount/100.0)*.62;
        double speed=1+noise(seed)*.012*(amount/100.0);
        if(noise(seed)>.91f && amount>55) speed=-speed;
        double center=start+grain*.5+jitter;
        for(int j=0;j<grain;++j) {
            int dest=start+j;
            if(dest<0 || dest>=static_cast<int>(n)) continue;
            double pos=center+(j-grain*.5)*speed; float w=window[j];
            l[dest]+=read(audio.left,pos)*w; r[dest]+=read(audio.right,pos)*w; weight[dest]+=w;
        }
    }
    float wet=std::clamp(amount,0,100)*.0085f;
    for(size_t i=0;i<n;++i) if(weight[i]>.0001f) {
        audio.left[i]=audio.left[i]*(1-wet)+l[i]/weight[i]*wet;
        audio.right[i]=audio.right[i]*(1-wet)+r[i]/weight[i]*wet;
    }
}
inline void effects(Audio& audio,const Settings& s,const std::atomic<bool>* cancel) {
    size_t n=audio.left.size(); if(!n) return;
    int echoDelay=static_cast<int>(sampleRate*60.0/std::clamp(s.bpm,60,160)*.75);
    std::vector<float> echoL(echoDelay),echoR(echoDelay);
    const int lengths[]={1493,1877,2131,2593};
    std::array<std::vector<float>,4> lines;
    std::array<size_t,4> pos{};
    std::array<float,4> damp{};
    for(int j=0;j<4;++j) lines[j].assign(lengths[j],0);
    float filterL=0,filterR=0, lpL=0,lpR=0;
    float cutoff=650.0f+std::clamp(s.tone,0,100)*105.0f;
    float alpha=1-std::exp(static_cast<float>(-2*pi*cutoff/sampleRate));
    float rev=std::clamp(s.space,0,100)*.01f, echo=std::clamp(s.echo,0,100)*.006f;
    // Warm up the delay network for seamless loops.
    int passes=audio.loop?2:1;
    for(int pass=0;pass<passes;++pass) for(size_t i=0;i<n;++i) {
        if((i&4095)==0 && cancel && cancel->load()) return;
        float inL=audio.left[i], inR=audio.right[i];
        filterL+=alpha*(inL-filterL); filterR+=alpha*(inR-filterR);
        lpL+=alpha*(filterL-lpL); lpR+=alpha*(filterR-lpR);
        size_t e=(pass*n+i)%echoDelay;
        float el=echoL[e], er=echoR[e];
        echoL[e]=lpL+er*.28f; echoR[e]=lpR+el*.28f;
        float l=lpL+el*echo, r=lpR+er*echo;
        std::array<float,4> tap{};
        for(int j=0;j<4;++j) {
            float v=lines[j][pos[j]]; damp[j]+=.19f*(v-damp[j]); tap[j]=damp[j];
        }
        float mix[]={tap[0]+tap[1]+tap[2]+tap[3],tap[0]-tap[1]+tap[2]-tap[3],
                     tap[0]+tap[1]-tap[2]-tap[3],tap[0]-tap[1]-tap[2]+tap[3]};
        float feedback=.48f+.35f*rev;
        for(int j=0;j<4;++j) {
            lines[j][pos[j]]=(j%2? r:l)*.30f+mix[j]*.5f*feedback;
            pos[j]=(pos[j]+1)%lines[j].size();
        }
        if(pass==passes-1) {
            float outL=l+rev*.48f*(tap[0]+tap[2]-tap[3]);
            float outR=r+rev*.48f*(tap[1]+tap[3]-tap[2]);
            audio.left[i]=outL/(1+std::abs(outL)*.12f);
            audio.right[i]=outR/(1+std::abs(outR)*.12f);
        }
    }
}
inline Audio render(const Pattern& p,const Settings& s,bool loop,const std::atomic<bool>* cancel=nullptr) {
    double beat=60.0/std::clamp(s.bpm,60,160);
    int body=static_cast<int>(std::llround(std::clamp(s.bars,2,16)*4*beat*sampleRate));
    int tail=static_cast<int>(sampleRate*5.0);
    Audio out; out.loop=loop;
    out.left.assign(body+tail,0); out.right.assign(body+tail,0);
    auto add=[&](const std::vector<Note>& notes,bool top) {
        int voice=0;
        for(auto n:notes) {
            if(cancel && cancel->load()) return;
            int kind=std::clamp(s.sound,0,3);
            auto seed=static_cast<std::uint32_t>(s.seed+7919*(++voice)+(top?37:0));
            if(kind==3) {
                addVoice(out,n,beat,0,top?.13f:.085f,voice,seed,cancel);
                addVoice(out,n,beat,1,top?.095f:.035f,voice,seed+7,cancel);
                if(!top) addVoice(out,n,beat,2,.032f,voice,seed+19,cancel);
            } else addVoice(out,n,beat,kind,top?.18f:.105f,voice,seed,cancel);
        }
    };
    add(p.harmony,false); add(p.top,true);
    if(cancel && cancel->load()) return {};
    if(loop) {
        for(int i=body;i<body+tail;++i) {
            int dest=(i-body)%body; out.left[dest]+=out.left[i]; out.right[dest]+=out.right[i];
        }
        out.left.resize(body); out.right.resize(body);
    }
    granulate(out,s.texture,loop,static_cast<std::uint32_t>(s.seed+12345),cancel);
    if(cancel && cancel->load()) return {};
    effects(out,s,cancel);
    if(cancel && cancel->load()) return {};
    if(!loop) {
        int fade=sampleRate;
        for(int i=0;i<fade;++i) {
            size_t at=out.left.size()-fade+i; float f=1-static_cast<float>(i)/fade;
            out.left[at]*=f; out.right[at]*=f;
        }
    }
    float peak=0;
    for(size_t i=0;i<out.left.size();++i) peak=std::max({peak,std::abs(out.left[i]),std::abs(out.right[i])});
    float gain=peak>1e-6f?.86f/peak:1;
    for(size_t i=0;i<out.left.size();++i) {out.left[i]*=gain; out.right[i]*=gain;}
    return out;
}
}
