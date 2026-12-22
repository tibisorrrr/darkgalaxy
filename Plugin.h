#pragma once
#include "GalaxyAudio.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <functional>
#include <memory>

class GalaxyProcessor final : public juce::AudioProcessor {
public:
    GalaxyProcessor();
    const juce::String getName() const override {return "Galaxy";}
    void prepareToPlay(double,int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool acceptsMidi() const override {return false;}
    bool producesMidi() const override {return true;}
    bool isMidiEffect() const override {return false;}
    double getTailLengthSeconds() const override {return 0;}
    int getNumPrograms() override {return 1;}
    int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override {return {};}
    void changeProgramName(int,const juce::String&) override {}
    bool hasEditor() const override {return true;}
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    galaxy::Settings getSettings();
    galaxy::Pattern getPattern();
    void generate(galaxy::Settings,bool keepChords);
    juce::MemoryBlock midiFile(int section); // 0 both, 1 chords, 2 top
    void setPreview(std::unique_ptr<galaxy::Audio>);
    void togglePreview();
    void stopPreview();
    std::atomic<bool> previewPlaying{false};
    std::atomic<unsigned> revision{0};
private:
    juce::CriticalSection lock;
    galaxy::Settings settings;
    galaxy::Pattern pattern;
    struct Timed {double beat,length; int pitch,velocity,channel;};
    struct Frame {
        std::array<Timed,2048> notes{};
        int count=0;
        double beats=16;
    };
    std::array<std::unique_ptr<Frame>,3> frames;
    std::atomic<int> middle{1};
    int front=0, back=2;
    double rate=44100, expected=0;
    bool playing=false;
    std::array<std::array<bool,128>,2> active{};
    void publish(); // producer holds lock
    void stop(juce::MidiBuffer&);
    juce::SpinLock previewLock;
    std::unique_ptr<galaxy::Audio> preview;
    double previewPosition=0;
    void renderPreview(juce::AudioBuffer<float>&);
};



