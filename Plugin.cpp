#include "Plugin.h"

GalaxyProcessor::GalaxyProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true)),
      pattern(galaxy::generate(settings)) {
    for(auto& f:frames) f=std::make_unique<Frame>();
    publish();
}
void GalaxyProcessor::prepareToPlay(double sampleRate,int) {
    rate=sampleRate>0?sampleRate:44100; playing=false;
    stopPreview();
    for(auto& a:active) a.fill(false);
}
void GalaxyProcessor::setPreview(std::unique_ptr<galaxy::Audio> next) {
    std::unique_ptr<galaxy::Audio> old;
    {
        const juce::SpinLock::ScopedLockType guard(previewLock);
        previewPlaying.store(false); previewPosition=0;
        old=std::move(preview); preview=std::move(next);
    }
}
void GalaxyProcessor::togglePreview() {
    const juce::SpinLock::ScopedLockType guard(previewLock);
    if(!preview || preview->left.empty()) return;
    bool next=!previewPlaying.load();
    if(next) previewPosition=0;
    previewPlaying.store(next);
}
void GalaxyProcessor::stopPreview() {
    const juce::SpinLock::ScopedLockType guard(previewLock);
    previewPlaying.store(false); previewPosition=0;
}
void GalaxyProcessor::renderPreview(juce::AudioBuffer<float>& audio) {
    if(!previewPlaying.load()) return;
    const juce::SpinLock::ScopedTryLockType guard(previewLock);
    if(!guard.isLocked() || !preview || preview->left.empty() || audio.getNumChannels()<2) return;
    auto n=preview->left.size(); double advance=galaxy::sampleRate/rate;
    auto* l=audio.getWritePointer(0); auto* r=audio.getWritePointer(1);
    for(int i=0;i<audio.getNumSamples();++i) {
        if(previewPosition>=n) {
            if(preview->loop) previewPosition=std::fmod(previewPosition,static_cast<double>(n));
            else {previewPlaying.store(false); previewPosition=0; break;}
        }
        size_t a=static_cast<size_t>(previewPosition), b=std::min(a+1,n-1);
        float frac=static_cast<float>(previewPosition-a);
        l[i]+=preview->left[a]+(preview->left[b]-preview->left[a])*frac;
        r[i]+=preview->right[a]+(preview->right[b]-preview->right[a])*frac;
        previewPosition+=advance;
    }
}
galaxy::Settings GalaxyProcessor::getSettings() {
    const juce::ScopedLock guard(lock); return settings;
}
galaxy::Pattern GalaxyProcessor::getPattern() {
    const juce::ScopedLock guard(lock); return pattern;
}
void GalaxyProcessor::publish() {
    auto& f=*frames[back]; f.count=0; f.beats=settings.bars*4.0;
    auto append=[&](const std::vector<galaxy::Note>& notes,int channel) {
        for(auto n:notes) if(f.count<static_cast<int>(f.notes.size()))
            f.notes[f.count++]={n.beat,n.length,n.pitch,n.velocity,channel};
    };
    append(pattern.harmony,1); append(pattern.top,2);
    back=middle.exchange(back|4,std::memory_order_acq_rel)&3;
    revision.fetch_add(1,std::memory_order_release);
}
void GalaxyProcessor::generate(galaxy::Settings next,bool keepChords) {
    const juce::ScopedLock guard(lock);
    if(keepChords) {
        next.key=settings.key; next.scale=settings.scale; next.bars=settings.bars;
        next.mood=settings.mood; next.voicing=settings.voicing; next.seed=settings.seed;
    } else {
        galaxy::makeHarmony(pattern,next);
    }
    settings=next; galaxy::makeTop(pattern,settings); publish();
}
void GalaxyProcessor::stop(juce::MidiBuffer& midi) {
    for(int c=0;c<2;++c) for(int n=0;n<128;++n) if(active[c][n]) {
        midi.addEvent(juce::MidiMessage::noteOff(c+1,n),0); active[c][n]=false;
    }
}
void GalaxyProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals; audio.clear(); renderPreview(audio); midi.clear();
    bool changed=false;
    if((middle.load(std::memory_order_acquire)&4)!=0) {
        front=middle.exchange(front,std::memory_order_acq_rel)&3; changed=true;
    }
    auto* head=getPlayHead();
    if(!head) {if(playing || changed) stop(midi); playing=false; return;}
    auto pos=head->getPosition();
    if(!pos || !pos->getIsPlaying() || !pos->getPpqPosition() || !pos->getBpm()) {
        if(playing || changed) stop(midi); playing=false; return;
    }
    double ppq=*pos->getPpqPosition(), bpm=*pos->getBpm();
    int samples=audio.getNumSamples();
    if(!std::isfinite(ppq) || !std::isfinite(bpm) || bpm<20 || bpm>400 ||
       std::abs(ppq)>1e8 || samples<1) {
        stop(midi); playing=false; return;
    }
    double step=bpm/(60.0*rate), end=ppq+samples*step;
    bool seek=!playing || changed || std::abs(ppq-expected)>2*step;
    if(seek && playing) stop(midi);
    const auto& f=*frames[front];
    long long first=static_cast<long long>(std::floor(ppq/f.beats));
    long long last=static_cast<long long>(std::floor(end/f.beats));
    // Bound work for unusual host buffer sizes.
    for(long long cycle=first;cycle<=last && cycle<first+4;++cycle) {
        double origin=cycle*f.beats;
        for(int i=0;i<f.count;++i) {
            const auto& n=f.notes[i]; double on=origin+n.beat, off=on+n.length;
            auto offset=[&](double t) {return std::clamp(static_cast<int>((t-ppq)/step),0,samples-1);};
            if(on>=ppq && on<end)
                midi.addEvent(juce::MidiMessage::noteOn(n.channel,n.pitch,static_cast<juce::uint8>(n.velocity)),offset(on));
            else if(seek && on<ppq && off>ppq)
                midi.addEvent(juce::MidiMessage::noteOn(n.channel,n.pitch,static_cast<juce::uint8>(n.velocity)),0);
            if(off>=ppq && off<end)
                midi.addEvent(juce::MidiMessage::noteOff(n.channel,n.pitch),offset(off));
        }
    }
    for(const auto meta:midi) {
        auto m=meta.getMessage(); int c=m.getChannel()-1, n=m.getNoteNumber();
        if(c>=0 && c<2 && n>=0 && n<128) {
            if(m.isNoteOn()) active[c][n]=true;
            else if(m.isNoteOff()) active[c][n]=false;
        }
    }
    playing=true; expected=end;
}

juce::MemoryBlock GalaxyProcessor::midiFile(int section) {
    const juce::ScopedLock guard(lock);
    juce::MidiFile file; file.setTicksPerQuarterNote(960);
    auto track=[&](const std::vector<galaxy::Note>& notes,int channel,const char* name) {
        juce::MidiMessageSequence seq;
        auto title=juce::MidiMessage::textMetaEvent(3,name); title.setTimeStamp(0); seq.addEvent(title);
        for(auto n:notes) {
            auto on=juce::MidiMessage::noteOn(channel,n.pitch,static_cast<juce::uint8>(n.velocity));
            auto off=juce::MidiMessage::noteOff(channel,n.pitch);
            on.setTimeStamp(std::round(n.beat*960)); off.setTimeStamp(std::round((n.beat+n.length)*960));
            seq.addEvent(on); seq.addEvent(off);
        }
        auto end=juce::MidiMessage::endOfTrack(); end.setTimeStamp(settings.bars*4*960); seq.addEvent(end);
        file.addTrack(seq);
    };
    if(section!=2) track(pattern.harmony,1,"Galaxy chords");
    if(section!=1) track(pattern.top,2,"Galaxy top");
    juce::MemoryOutputStream out;
    if(!file.writeTo(out,1)) return {};
    return out.getMemoryBlock();
}
void GalaxyProcessor::getStateInformation(juce::MemoryBlock& dest) {
    const juce::ScopedLock guard(lock);
    juce::XmlElement x("Galaxy");
    x.setAttribute("version",1);
    x.setAttribute("key",settings.key); x.setAttribute("scale",settings.scale);
    x.setAttribute("bars",settings.bars); x.setAttribute("mood",settings.mood);
    x.setAttribute("voicing",settings.voicing); x.setAttribute("swing",settings.swing);
    x.setAttribute("density",settings.density); x.setAttribute("tension",settings.tension);
    x.setAttribute("octave",settings.registerOctave); x.setAttribute("seed",settings.seed);
    x.setAttribute("topSeed",settings.topSeed);
    x.setAttribute("sound",settings.sound); x.setAttribute("bpm",settings.bpm);
    x.setAttribute("texture",settings.texture); x.setAttribute("space",settings.space); x.setAttribute("loop",settings.loop);
    x.setAttribute("tone",settings.tone); x.setAttribute("echo",settings.echo);
    auto* chords=x.createNewChildElement("Chords");
    for(auto& b:pattern.chords) {
        auto* bar=chords->createNewChildElement("Bar"); bar->setAttribute("degree",b.degree);
        for(int pitch:b.pitches) bar->createNewChildElement("Pitch")->setAttribute("n",pitch);
    }
    auto notes=[&](const char* name,const std::vector<galaxy::Note>& v) {
        auto* list=x.createNewChildElement(name);
        for(auto n:v) {auto* e=list->createNewChildElement("Note"); e->setAttribute("beat",n.beat);
            e->setAttribute("length",n.length); e->setAttribute("pitch",n.pitch); e->setAttribute("velocity",n.velocity);}
    };
    notes("Harmony",pattern.harmony); notes("Top",pattern.top); copyXmlToBinary(x,dest);
}
void GalaxyProcessor::setStateInformation(const void* data,int size) {
    auto x=getXmlFromBinary(data,size);
    if(!x || !x->hasTagName("Galaxy") || x->getIntAttribute("version")!=1) return;
    galaxy::Settings s;
    auto val=[&](const char* name,int def,int lo,int hi) {return std::clamp(x->getIntAttribute(name,def),lo,hi);};
    s.key=val("key",0,0,11); s.scale=val("scale",0,0,3); s.bars=val("bars",4,1,16);
    s.mood=val("mood",0,0,3); s.voicing=val("voicing",2,0,2); s.swing=val("swing",18,0,60);
    s.density=val("density",48,0,100); s.tension=val("tension",35,0,100);
    s.registerOctave=val("octave",4,3,6); s.seed=val("seed",42,0,999999); s.topSeed=val("topSeed",73,0,999999);
    s.sound=val("sound",0,0,3); s.bpm=val("bpm",84,60,160);
    s.texture=val("texture",30,0,100); s.space=val("space",55,0,100); s.loop=val("loop",1,0,1);
    s.tone=val("tone",38,0,100); s.echo=val("echo",18,0,100);
    auto p=galaxy::generate(s);
    if(auto* chords=x->getChildByName("Chords")) {
        std::vector<galaxy::Bar> bars;
        for(auto* b=chords->getFirstChildElement();b && bars.size()<16;b=b->getNextElement()) {
            galaxy::Bar bar; bar.degree=std::clamp(b->getIntAttribute("degree"),0,6);
            for(auto* n=b->getFirstChildElement();n && bar.pitches.size()<5;n=n->getNextElement())
                bar.pitches.push_back(std::clamp(n->getIntAttribute("n",60),0,127));
            bars.push_back(std::move(bar));
        }
        if(bars.size()==static_cast<size_t>(s.bars)) p.chords=std::move(bars);
    }
    auto read=[&](const char* name,std::vector<galaxy::Note>& target) {
        if(auto* list=x->getChildByName(name)) {
            std::vector<galaxy::Note> v;
            for(auto* n=list->getFirstChildElement();n && v.size()<1000;n=n->getNextElement()) {
                double beat=n->getDoubleAttribute("beat"), len=n->getDoubleAttribute("length");
                if(!std::isfinite(beat) || !std::isfinite(len) || beat<0 || beat>=s.bars*4 || len<=0) continue;
                v.push_back({beat,std::min(len,s.bars*4.0-beat),std::clamp(n->getIntAttribute("pitch",60),0,127),
                    std::clamp(n->getIntAttribute("velocity",90),1,127)});
            }
            target=std::move(v);
        }
    };
    read("Harmony",p.harmony); read("Top",p.top);
    const juce::ScopedLock guard(lock); settings=s; pattern=std::move(p); publish();
}



