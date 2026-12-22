#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace galaxy {
struct Settings {
    int key=0, scale=0, bars=4, mood=0, voicing=2;
    int swing=18, density=48, tension=40, registerOctave=4;
    int seed=42, topSeed=73;
    int sound=0, bpm=84, texture=30, space=55, loop=1, tone=38, echo=18;
};
struct Note {double beat=0, length=1; int pitch=60, velocity=100;};
struct Bar {int degree=0; std::vector<int> pitches;};
struct Pattern {std::vector<Bar> chords; std::vector<Note> harmony, top;};
inline constexpr const char* keys[]={"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
inline constexpr const char* scales[]={"Natural minor","Dorian","Phrygian","Harmonic minor"};
inline constexpr const char* moods[]={"Dusty soul","Phrygian noir","Crime jazz","Frozen night"};
inline constexpr const char* voicings[]={"Triads","Sevenths","Extended jazz"};
inline constexpr int intervals[4][7]={
    {0,2,3,5,7,8,10},{0,2,3,5,7,9,10},{0,1,3,5,7,8,10},{0,2,3,5,7,8,11}
};
inline int degreePitch(const Settings& s,int degree) {
    int octave=static_cast<int>(std::floor(degree/7.0));
    return s.key+intervals[std::clamp(s.scale,0,3)][degree-octave*7]+12*octave;
}
struct Random {
    std::mt19937 engine;
    explicit Random(int seed):engine(static_cast<std::uint32_t>(seed)) {}
    int between(int a,int b) {return std::uniform_int_distribution<int>(a,b)(engine);}
    bool chance(int p) {return between(0,99)<std::clamp(p,0,100);}
    double unit() {return std::uniform_real_distribution<double>(0,1)(engine);}
};
inline int nearestClass(int pc,int target,int low,int high) {
    int best=low, distance=1000;
    for(int n=low;n<=high;++n) if((n%12+12)%12==(pc%12+12)%12 && std::abs(n-target)<distance) {
        best=n; distance=std::abs(n-target);
    }
    return best;
}
struct ChordSpec {int degree, root, quality;}; // root is semitones above tonic
inline void makeHarmony(Pattern& p,const Settings& s) {
    // Minor, major, dominant flat-nine, diminished, minor-major, suspended.
    static constexpr int qualities[6][5]={
        {0,3,7,10,14},{0,4,7,11,14},{0,4,7,10,13},
        {0,3,6,9,13},{0,3,7,11,14},{0,5,7,10,14}};
    static constexpr ChordSpec progressions[4][4][4]={
        {{{0,0,0},{5,8,1},{1,1,1},{4,7,2}},
         {{0,0,4},{3,5,0},{6,10,1},{4,7,2}},
         {{0,0,0},{6,10,1},{5,8,1},{4,7,2}},
         {{0,0,0},{2,3,1},{5,8,1},{1,1,1}}},
        {{{0,0,0},{1,1,1},{0,0,4},{6,10,0}},
         {{0,0,0},{1,1,1},{5,8,1},{1,1,1}},
         {{0,0,4},{6,11,3},{0,0,0},{1,1,1}},
         {{0,0,0},{3,5,5},{1,1,1},{0,0,0}}},
        {{{0,0,0},{2,3,1},{1,1,1},{4,7,2}},
         {{0,0,4},{5,8,1},{3,5,0},{4,7,2}},
         {{0,0,0},{6,10,1},{1,1,1},{4,7,2}},
         {{0,0,0},{1,2,3},{4,7,2},{0,0,4}}},
        {{{0,0,4},{5,8,1},{3,5,5},{1,1,1}},
         {{0,0,0},{6,10,1},{1,1,1},{5,8,1}},
         {{0,0,4},{3,5,5},{6,10,1},{1,1,1}},
         {{0,0,0},{1,1,1},{5,8,1},{6,10,1}}}
    };
    // Rhythms in sixteenths. Negative entries terminate a bar's attacks.
    static constexpr int hits[8][4]={
        {0,10,-1,-1},{0,7,14,-1},{2,11,-1,-1},{0,12,-1,-1},
        {0,6,11,-1},{3,10,15,-1},{0,-1,-1,-1},{0,9,13,-1}};
    Random r(s.seed);
    int mood=std::clamp(s.mood,0,3), prog=r.between(0,3), rhythm=r.between(0,7);
    int bars=std::clamp(s.bars,1,16), voices=std::clamp(s.voicing,0,2)+3;
    p.chords.clear(); p.harmony.clear();
    std::vector<int> previous;
    for(int b=0;b<bars;++b) {
        int phrase=b%4;
        auto spec=progressions[mood][prog][phrase];
        if(b>=4 && phrase==3 && r.chance(s.tension/2)) spec={4,7,2};
        // Follow the selected scale for diatonic roots, preserving borrowed chords.
        static constexpr int naturalRoots[]={0,2,3,5,7,8,10};
        if(spec.root==naturalRoots[spec.degree])
            spec.root=intervals[std::clamp(s.scale,0,3)][spec.degree];
        int rootPc=(s.key+spec.root)%12;
        int bass=nearestClass(rootPc,43,34,52);
        Bar bar; bar.degree=spec.degree; bar.pitches.push_back(bass);
        // Keep the bass separate and move upper voices toward the previous voicing.
        const int* q=qualities[spec.quality];
        int tones[4]={1,2,3,4};
        if(voices==5) {tones[0]=1; tones[1]=3; tones[2]=4; tones[3]=2;}
        for(int v=0;v<voices-1;++v) {
            int interval=q[tones[v]], pc=(rootPc+interval)%12;
            int target=bass+12+interval;
            if(!previous.empty() && v+1<static_cast<int>(previous.size())) target=previous[v+1];
            int candidate=nearestClass(pc,target,std::max(48,bass+5),79);
            while(std::find(bar.pitches.begin(),bar.pitches.end(),candidate)!=bar.pitches.end() && candidate+12<=83)
                candidate+=12;
            bar.pitches.push_back(candidate);
        }
        std::sort(bar.pitches.begin(),bar.pitches.end()); previous=bar.pitches;
        int pattern=(rhythm+(phrase==1?1:phrase==3?3:0)+(b>=4?1:0))%8;
        if(mood==3 && r.chance(55)) pattern=6;
        std::vector<int> attacks;
        for(int step:hits[pattern]) if(step>=0) attacks.push_back(step);
        for(size_t h=0;h<attacks.size();++h) {
            double start=attacks[h]*.25;
            if(attacks[h]%2) start+=std::clamp(s.swing,0,60)*.0011;
            double end=h+1<attacks.size()?attacks[h+1]*.25:4.0;
            double gate=(h+1==attacks.size()?.91:.68)*(end-start);
            int velocity=r.between(76,92)-(h?9:0);
            for(size_t v=0;v<bar.pitches.size();++v) {
                double spread=v*r.unit()*.009;
                double length=std::max(.025,gate-spread)*(v==0?1.03:1.0);
                length=std::min(length,4.0-start-spread-.002);
                p.harmony.push_back({b*4.0+start+spread,length,bar.pitches[v],
                    std::clamp(velocity+static_cast<int>(v%2)*3-static_cast<int>(v),1,127)});
            }
        }
        p.chords.push_back(std::move(bar));
    }
}
struct Cell {int step, degree, length;};
inline void makeTop(Pattern& p,const Settings& s) {
    // Two-bar melodic cells, with an answer and a turnaround.
    static constexpr Cell cells[6][2][6]={
        {{{0,0,3},{3,2,1},{6,1,2},{10,4,3},{14,2,1},{-1,0,0}},
         {{1,4,2},{4,2,3},{9,1,2},{12,0,3},{-1,0,0},{-1,0,0}}},
        {{{0,4,2},{4,3,2},{7,1,1},{10,0,4},{15,-1,1},{-1,0,0}},
         {{2,1,2},{6,0,2},{9,-2,2},{13,0,2},{-1,0,0},{-1,0,0}}},
        {{{0,0,4},{7,3,2},{11,2,1},{14,1,2},{-1,0,0},{-1,0,0}},
         {{0,4,3},{5,2,2},{9,0,4},{14,-1,2},{-1,0,0},{-1,0,0}}},
        {{{1,2,2},{4,0,2},{8,-1,2},{11,2,3},{15,3,1},{-1,0,0}},
         {{0,4,2},{3,3,1},{6,1,3},{11,0,4},{-1,0,0},{-1,0,0}}},
        {{{0,0,2},{2,1,1},{5,2,3},{10,1,2},{13,-1,2},{-1,0,0}},
         {{1,0,3},{6,3,2},{9,2,2},{13,0,2},{-1,0,0},{-1,0,0}}},
        {{{0,4,3},{5,2,3},{10,0,3},{14,1,1},{-1,0,0},{-1,0,0}},
         {{0,2,2},{4,1,2},{8,0,4},{14,-1,2},{-1,0,0},{-1,0,0}}}
    };
    Random r(s.topSeed); p.top.clear(); if(p.chords.empty()) return;
    int motif=r.between(0,5), answer=r.between(0,5);
    int base=12*(std::clamp(s.registerOctave,3,6)+1)+s.key, last=base;
    for(int b=0;b<static_cast<int>(p.chords.size());++b) {
        const auto& chord=p.chords[b]; int phrase=b%4;
        int selected=phrase<2?motif:answer;
        if(phrase==3) selected=motif;
        const auto& cell=cells[selected][b%2];
        for(int i=0;i<6 && cell[i].step>=0;++i) {
            auto c=cell[i];
            bool anchor=i==0 || i==3;
            if(s.density==0 || (!anchor && !r.chance(22+s.density*3/4))) continue;
            int d=chord.degree+c.degree;
            if(phrase==3 && i>=2) d=(i==3?0:d-1);
            if(phrase==2 && i==0 && r.chance(45)) d+=2;
            int target=base+degreePitch(s,d)-s.key;
            target=nearestClass(target%12,target,base-7,std::min(114,base+19));
            if(!chord.pitches.empty() && (anchor || c.step%4==0 || r.chance(35))) {
                int best=target, dist=1000;
                for(int cp:chord.pitches) for(int octave=-1;octave<=2;++octave) {
                    int n=cp+12*octave;
                    if(n<base-7 || n>std::min(114,base+19)) continue;
                    int cost=std::abs(n-target)*2+std::abs(n-last)/3;
                    if(cost<dist) {best=n; dist=cost;}
                }
                target=best;
            }
            if(!anchor && r.chance(s.tension/2)) {
                // Chromatic approach into the next motif tone.
                target+=r.chance(50)?-1:1;
            }
            target=std::clamp(target,0,127);
            double start=b*4.0+c.step*.25;
            if(c.step%2) start+=std::clamp(s.swing,0,60)*.0011;
            if(c.step>0) start+=r.unit()*.012;
            double length=c.length*.25*r.between(78,98)/100.0;
            length=std::min(length,(b+1)*4.0-start-.002);
            if(length>0) p.top.push_back({start,length,target,std::clamp(r.between(84,105)-(anchor?0:7),1,127)});
            last=target;
        }
    }
}
inline Pattern generate(const Settings& s) {Pattern p; makeHarmony(p,s); makeTop(p,s); return p;}
}
