#include "GalaxyAudio.h"
#include <cstdlib>
#include <iostream>
static void check(bool ok,const char* message) {
    if(!ok) {std::cerr<<"Failed: "<<message<<"\n"; std::exit(1);}
}
int main() {
    galaxy::Settings s; s.bars=2; s.bpm=160; s.density=25;
    auto p=galaxy::generate(s);
    for(int sound=0;sound<4;++sound) {
        s.sound=sound;
        auto a=galaxy::render(p,s,true);
        auto expected=static_cast<size_t>(std::llround(2*4*60.0/s.bpm*galaxy::sampleRate));
        check(a.left.size()==expected && a.right.size()==expected,"loop length");
        float peak=0;
        for(size_t i=0;i<a.left.size();++i) {
            check(std::isfinite(a.left[i]) && std::isfinite(a.right[i]),"finite audio");
            peak=std::max({peak,std::abs(a.left[i]),std::abs(a.right[i])});
        }
        check(peak>.1f && peak<=.881f,"normalized audio");
    }
    std::atomic<bool> cancel{true};
    check(galaxy::render(p,s,true,&cancel).left.empty(),"cancel render");
    s.sound=0; s.texture=0; s.space=0; s.echo=0;
    auto dry=galaxy::render(p,s,true);
    s.texture=80; s.space=75; s.echo=45;
    auto wet=galaxy::render(p,s,true);
    double difference=0;
    for(size_t i=0;i<dry.left.size();++i) difference+=std::abs(dry.left[i]-wet.left[i]);
    check(difference>1,"effects change the audio");
    auto tail=galaxy::render(p,s,false);
    check(tail.seconds()>2.9+2*4*60.0/s.bpm,"one-shot tail");
    std::cout<<"Audio tests passed\n";
}

