#pragma once
#include "Plugin.h"
#include "GalaxyExport.h"

class GalaxyEditor final : public juce::AudioProcessorEditor {
public:
    explicit GalaxyEditor(GalaxyProcessor&);
    ~GalaxyEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Result {
        juce::File wave, mp3;
        std::unique_ptr<galaxy::Audio> audio;
        std::array<float,256> waveform{};
        bool mp3Ok=false, waveOk=false;
        ~Result() {wave.deleteFile(); mp3.deleteFile();}
    };
    class WaveView final : public juce::Component {
    public:
        std::array<float,256> values{};
        void paint(juce::Graphics&) override;
    };
    class DragTile final : public juce::Component {
    public:
        std::function<juce::File()> file;
        bool ready=false;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override {started=false;}
        void mouseDrag(const juce::MouseEvent&) override;
    private: bool started=false;
    };
    struct Field {juce::Label label; juce::ComboBox box;};
    GalaxyProcessor& proc;
    juce::LookAndFeel_V4 look;
    juce::Image backdrop;
    std::array<Field,6> fields;
    juce::Slider bpm, density, tension, swing, space, texture, tone, echo;
    std::array<juce::Label,8> sliderLabels;
    juce::ToggleButton loop{"Loop audio"}, lockChords{"Lock chords"};
    juce::TextButton generate{"Generate audio"}, newTop{"New top"}, play{"Play"}, stop{"Stop"},
        save{"Save audio"}, midi{"Save MIDI"};
    juce::ComboBox format;
    juce::Label status, formatLabel;
    WaveView wave;
    DragTile drag;
    bool busy=false;
    std::shared_ptr<Result> current;
    std::vector<std::shared_ptr<Result>> history;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ThreadPool worker{1};
    std::shared_ptr<std::atomic<bool>> cancellation;
    galaxy::Settings readControls();
    void applyControls(const galaxy::Settings&);
    void renderAudio(bool newTop,bool existing=false);
    void finishRender(std::shared_ptr<Result>);
    juce::File selectedFile() const;
    void saveFile(bool midiFile);
    void makeBackdrop();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GalaxyEditor)
};

