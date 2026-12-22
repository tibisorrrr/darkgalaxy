#include "Engine.h"
#include <cstdlib>
#include <iostream>
static void check(bool ok,const char* text) {
    if(!ok) {std::cerr<<"Failed: "<<text<<"\n"; std::exit(1);}
}
int main() {
    for(int key=0;key<12;++key) for(int scale=0;scale<4;++scale)
    for(int mood=0;mood<4;++mood) for(int voice=0;voice<3;++voice)
    for(int bars:{2,4,8,16}) {
        galaxy::Settings s; s.key=key; s.scale=scale; s.mood=mood; s.voicing=voice; s.bars=bars;
        auto p=galaxy::generate(s), q=galaxy::generate(s);
        check(p.chords.size()==static_cast<size_t>(bars),"bar count");
        check(!p.harmony.empty() && !p.top.empty(),"notes generated");
        check(p.top.size()==q.top.size() && p.harmony.size()==q.harmony.size(),"deterministic size");
        auto validate=[&](const std::vector<galaxy::Note>& notes) {
            for(auto n:notes) check(n.pitch>=0 && n.pitch<=127 && n.velocity>=1 && n.velocity<=127 &&
                n.beat>=0 && n.length>0 && n.beat+n.length<=bars*4.0+1e-8,"note bounds");
        };
        validate(p.harmony); validate(p.top);
        for(size_t i=0;i<p.top.size();++i)
            check(p.top[i].pitch==q.top[i].pitch && p.top[i].beat==q.top[i].beat,"deterministic top");
        auto chords=p.chords; ++s.topSeed; galaxy::makeTop(p,s);
        check(p.chords.size()==chords.size(),"top preserves chords");
        for(size_t i=0;i<chords.size();++i) check(p.chords[i].pitches==chords[i].pitches,"chord lock");
    }
    std::cout<<"Engine tests passed\n";
}

