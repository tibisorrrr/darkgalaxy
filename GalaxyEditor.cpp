#include "GalaxyEditor.h"

namespace {
const juce::Colour ink(0xfff0efff), muted(0xffaeb3d6), violet(0xff9a73ff),
    cyan(0xff69d8ff), panel(0xff191b34), edge(0xff37385c), dark(0xff0a0a19);
template<size_t N> void fill(juce::ComboBox& box,const char* const (&names)[N]) {
    for(size_t i=0;i<N;++i) box.addItem(names[i],static_cast<int>(i)+1);
}
void label(juce::Label& l,const char* text) {
    l.setText(text,juce::dontSendNotification); l.setColour(juce::Label::textColourId,muted); l.setFont(juce::Font(juce::FontOptions(13.0f)));
}
}
GalaxyEditor::GalaxyEditor(GalaxyProcessor& p):AudioProcessorEditor(p),proc(p) {
    look.setColour(juce::TextButton::buttonColourId,edge);
    look.setColour(juce::TextButton::buttonOnColourId,violet);
    look.setColour(juce::TextButton::textColourOffId,ink);
    look.setColour(juce::ComboBox::backgroundColourId,panel);
    look.setColour(juce::ComboBox::outlineColourId,edge);
    look.setColour(juce::ComboBox::textColourId,ink);
    look.setColour(juce::PopupMenu::backgroundColourId,panel);
    look.setColour(juce::PopupMenu::textColourId,ink);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId,edge);
    look.setColour(juce::Slider::trackColourId,violet);
    look.setColour(juce::Slider::thumbColourId,cyan);
    look.setColour(juce::Slider::backgroundColourId,edge);
    look.setColour(juce::ToggleButton::textColourId,ink);
    look.setColour(juce::ToggleButton::tickColourId,cyan);
    setLookAndFeel(&look);
    const char* names[]={"Key","Scale","Bars","Mood","Voicing","Sound"};
    for(int i=0;i<6;++i) {
        label(fields[i].label,names[i]); addAndMakeVisible(fields[i].label); addAndMakeVisible(fields[i].box);
    }
    fill(fields[0].box,galaxy::keys); fill(fields[1].box,galaxy::scales);
    for(int b:{2,4,8,16}) fields[2].box.addItem(juce::String(b),fields[2].box.getNumItems()+1);
    fill(fields[3].box,galaxy::moods); fill(fields[4].box,galaxy::voicings);
    for(const char* s:{"Dark piano","Dark bells","Dark pads","Piano + bells + pads"})
        fields[5].box.addItem(s,fields[5].box.getNumItems()+1);
    juce::Slider* sliders[]={&bpm,&density,&tension,&swing,&space,&texture,&tone,&echo};
    const char* titles[]={"Tempo (BPM)","Top density","Tension","Swing","Reverb","Granulation","Brightness","Echo"};
    int lo[]={60,0,0,0,0,0,0,0}, hi[]={160,100,100,60,100,100,100,100};
    for(int i=0;i<8;++i) {
        label(sliderLabels[i],titles[i]); addAndMakeVisible(sliderLabels[i]); addAndMakeVisible(*sliders[i]);
        sliders[i]->setSliderStyle(juce::Slider::LinearHorizontal);
        sliders[i]->setTextBoxStyle(juce::Slider::TextBoxRight,false,40,22);
        sliders[i]->setRange(lo[i],hi[i],1);
    }
    for(auto* c:std::array<juce::Component*,11>{&loop,&lockChords,&generate,&newTop,&play,&stop,
                                               &save,&midi,&format,&formatLabel,&status}) addAndMakeVisible(*c);
    addAndMakeVisible(wave); addAndMakeVisible(drag);
    label(formatLabel,"Audio format"); label(status,"Preparing audio...");
    format.addItem("MP3",1); format.addItem("WAV 24-bit",2); format.setSelectedId(1,juce::dontSendNotification);
    generate.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff6146ae));
    generate.onClick=[this]{renderAudio(false);}; newTop.onClick=[this]{renderAudio(true);};
    play.onClick=[this]{proc.togglePreview(); play.setButtonText(proc.previewPlaying.load()?"Replay":"Play");};
    stop.onClick=[this]{proc.stopPreview(); play.setButtonText("Play");};
    save.onClick=[this]{saveFile(false);}; midi.onClick=[this]{saveFile(true);};
    drag.file=[this]{return selectedFile();};
    format.onChange=[this]{drag.ready=selectedFile().existsAsFile(); drag.repaint();};
    applyControls(proc.getSettings()); setResizable(true,true); setResizeLimits(900,650,1500,1000);
    setSize(1040,720); renderAudio(false,true);
}
GalaxyEditor::~GalaxyEditor() {
    if(cancellation) cancellation->store(true);
    worker.removeAllJobs(false,-1);
    proc.stopPreview(); chooser.reset(); setLookAndFeel(nullptr);
}
void GalaxyEditor::applyControls(const galaxy::Settings& s) {
    fields[0].box.setSelectedItemIndex(s.key,juce::dontSendNotification);
    fields[1].box.setSelectedItemIndex(s.scale,juce::dontSendNotification);
    const int bars[]={2,4,8,16}; int b=1;
    for(int i=0;i<4;++i) if(bars[i]==s.bars) b=i;
    fields[2].box.setSelectedItemIndex(b,juce::dontSendNotification);
    fields[3].box.setSelectedItemIndex(s.mood,juce::dontSendNotification);
    fields[4].box.setSelectedItemIndex(s.voicing,juce::dontSendNotification);
    fields[5].box.setSelectedItemIndex(s.sound,juce::dontSendNotification);
    bpm.setValue(s.bpm,juce::dontSendNotification); density.setValue(s.density,juce::dontSendNotification);
    tension.setValue(s.tension,juce::dontSendNotification); space.setValue(s.space,juce::dontSendNotification);
    texture.setValue(s.texture,juce::dontSendNotification); loop.setToggleState(s.loop!=0,juce::dontSendNotification);
    swing.setValue(s.swing,juce::dontSendNotification); tone.setValue(s.tone,juce::dontSendNotification);
    echo.setValue(s.echo,juce::dontSendNotification);
}
galaxy::Settings GalaxyEditor::readControls() {
    auto s=proc.getSettings();
    s.key=std::max(0,fields[0].box.getSelectedItemIndex()); s.scale=std::max(0,fields[1].box.getSelectedItemIndex());
    const int bars[]={2,4,8,16}; s.bars=bars[std::clamp(fields[2].box.getSelectedItemIndex(),0,3)];
    s.mood=std::max(0,fields[3].box.getSelectedItemIndex()); s.voicing=std::max(0,fields[4].box.getSelectedItemIndex());
    s.sound=std::max(0,fields[5].box.getSelectedItemIndex());
    s.bpm=static_cast<int>(bpm.getValue()); s.density=static_cast<int>(density.getValue());
    s.tension=static_cast<int>(tension.getValue()); s.space=static_cast<int>(space.getValue());
    s.texture=static_cast<int>(texture.getValue()); s.loop=loop.getToggleState()?1:0;
    s.swing=static_cast<int>(swing.getValue()); s.tone=static_cast<int>(tone.getValue());
    s.echo=static_cast<int>(echo.getValue()); return s;
}
void GalaxyEditor::renderAudio(bool newTop,bool existing) {
    if(busy) return;
    if(!existing) {
        auto s=readControls(); auto& random=juce::Random::getSystemRandom();
        if(!newTop) s.seed=random.nextInt(1000000);
        s.topSeed=random.nextInt(1000000);
        proc.generate(s,newTop || lockChords.getToggleState()); applyControls(proc.getSettings());
    }
    auto settings=proc.getSettings(); auto pattern=proc.getPattern();
    proc.stopPreview(); busy=true; generate.setEnabled(false); this->newTop.setEnabled(false);
    save.setEnabled(false); play.setEnabled(false); drag.ready=false; drag.repaint();
    status.setText("Rendering stereo audio and MP3...",juce::dontSendNotification);
    juce::Component::SafePointer<GalaxyEditor> safe(this);
    cancellation=std::make_shared<std::atomic<bool>>(false);
    auto cancel=cancellation;
    worker.addJob([safe,settings,pattern,cancel] {
        std::shared_ptr<Result> result;
        try {
            result=std::make_shared<Result>();
            result->audio=std::make_unique<galaxy::Audio>(galaxy::render(pattern,settings,settings.loop!=0,cancel.get()));
            if(cancel->load() || result->audio->left.empty()) return;
            const auto& a=*result->audio;
            for(size_t i=0;i<a.left.size();++i) {
                size_t bin=std::min<size_t>(255,i*256/a.left.size());
                result->waveform[bin]=std::max({result->waveform[bin],std::abs(a.left[i]),std::abs(a.right[i])});
            }
            auto name="Galaxy_"+juce::String(settings.bpm)+"BPM_"+juce::Uuid().toString().substring(0,8);
            result->wave=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name+".wav");
            result->mp3=result->wave.withFileExtension("mp3");
            result->waveOk=galaxy::writeWave(a,result->wave);
            result->mp3Ok=galaxy::writeMp3(a,result->mp3,cancel.get());
        } catch(...) {result.reset();}
        if(cancel->load()) return;
        juce::MessageManager::callAsync([safe,result]{if(safe) safe->finishRender(result);});
    });
}
void GalaxyEditor::finishRender(std::shared_ptr<Result> result) {
    busy=false; generate.setEnabled(true); newTop.setEnabled(true);
    if(!result || !result->audio) {
        save.setEnabled(false); play.setEnabled(false);
        status.setText("Render failed. Try again.",juce::dontSendNotification); return;
    }
    wave.values=result->waveform; wave.repaint();
    proc.setPreview(std::move(result->audio));
    current=result; history.push_back(result);
    format.setItemEnabled(1,result->mp3Ok);
    if(!result->mp3Ok) format.setSelectedId(2,juce::dontSendNotification);
    else format.setSelectedId(1,juce::dontSendNotification);
    save.setEnabled(result->waveOk || result->mp3Ok); play.setEnabled(true);
    drag.ready=selectedFile().existsAsFile(); drag.repaint();
    status.setText(result->mp3Ok?"Ready • MP3 and WAV available":result->waveOk?
        "Ready • WAV available. Windows MP3 encoder unavailable.":"Preview ready • Audio export failed.",juce::dontSendNotification);
}
juce::File GalaxyEditor::selectedFile() const {
    if(!current || busy) return {};
    return format.getSelectedId()==1 && current->mp3Ok?current->mp3:
           current->waveOk?current->wave:juce::File{};
}
void GalaxyEditor::saveFile(bool midiFile) {
    auto source=selectedFile();
    if(!midiFile && !source.existsAsFile()) return;
    auto ext=midiFile?".mid":format.getSelectedId()==1?".mp3":".wav";
    auto target=juce::File::getSpecialLocation(juce::File::userMusicDirectory)
        .getChildFile("Galaxy_"+juce::String(proc.getSettings().bpm)+"BPM"+ext);
    chooser=std::make_unique<juce::FileChooser>(midiFile?"Save MIDI":"Save audio",target,"*"+juce::String(ext));
    juce::Component::SafePointer<GalaxyEditor> safe(this);
    std::function<void(const juce::FileChooser&)> cb=[safe,midiFile,source,ext](const juce::FileChooser& fc) {
        if(!safe || fc.getResult()==juce::File{}) return;
        juce::MemoryBlock data;
        if(midiFile) data=safe->proc.midiFile(0); else source.loadFileAsData(data);
        bool ok=data.getSize()>0 && fc.getResult().withFileExtension(ext).replaceWithData(data.getData(),data.getSize());
        safe->status.setText(ok?"Saved successfully.":"Could not save the file.",juce::dontSendNotification);
    };
    chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|
        juce::FileBrowserComponent::warnAboutOverwriting,std::move(cb),nullptr);
}
void GalaxyEditor::makeBackdrop() {
    if(getWidth()<1 || getHeight()<1) return;
    backdrop=juce::Image(juce::Image::ARGB,getWidth(),getHeight(),true);
    juce::Graphics g(backdrop);
    juce::ColourGradient base(juce::Colour(0xff171333),0,0,dark,0,static_cast<float>(getHeight()),false);
    g.setGradientFill(base); g.fillAll();
    juce::Random random(81023);
    for(int i=0;i<18;++i) {
        float x=random.nextFloat()*getWidth(), y=random.nextFloat()*getHeight();
        float radius=90+random.nextFloat()*260;
        auto col=i%3==0?juce::Colour(0xff6a299b):i%3==1?juce::Colour(0xff163d82):juce::Colour(0xff512d89);
        juce::ColourGradient glow(col.withAlpha(.20f),x,y,dark.withAlpha(0.0f),x+radius,y,true);
        g.setGradientFill(glow); g.fillEllipse(x-radius,y-radius,radius*2,radius*2);
    }
    for(int i=0;i<850;++i) {
        float x=random.nextFloat()*getWidth(), y=random.nextFloat()*getHeight();
        float size=random.nextFloat()<.96f? .7f+random.nextFloat()*1.1f:2.5f;
        g.setColour((i%3?ink:cyan).withAlpha(.15f+random.nextFloat()*.52f));
        g.fillEllipse(x,y,size,size);
    }
    // A tilted spiral is painted once into the cached background.
    float gx=getWidth()*.66f, gy=76.0f;
    juce::ColourGradient core(cyan.withAlpha(.42f),gx,gy,violet.withAlpha(0.0f),gx+76,gy,true);
    g.setGradientFill(core); g.fillEllipse(gx-76,gy-40,152,80);
    for(int i=0;i<1800;++i) {
        float radius=12+random.nextFloat()*78;
        float angle=radius*.075f+(i%2?0.0f:3.14159f)+random.nextFloat()*.75f;
        float x=std::cos(angle)*radius, y=std::sin(angle)*radius*.39f;
        float px=gx+x*.96f-y*.28f, py=gy+x*.28f+y*.96f;
        float size=.45f+random.nextFloat()*1.25f;
        g.setColour((i%3?ink:cyan).withAlpha((1-radius/105)*(.2f+random.nextFloat()*.65f)));
        g.fillEllipse(px,py,size,size);
    }
    // A cached, shaded planet and tilted rings give the header a 3D illustration.
    float cx=getWidth()-123.0f, cy=82.0f, rad=57.0f;
    for(int i=18;i>=1;--i) {
        float r=rad+i*2.0f;
        g.setColour(violet.withAlpha(.008f)); g.fillEllipse(cx-r,cy-r,r*2,r*2);
    }
    auto rings=[&] {
        for(int i=0;i<5;++i) {
            float rx=83+i*3.0f, ry=22+i*1.6f;
            juce::Path ring; ring.addEllipse(cx-rx,cy-ry,rx*2,ry*2);
            ring.applyTransform(juce::AffineTransform::rotation(-.27f,cx,cy));
            g.setColour((i%2?cyan:violet).withAlpha(.34f+i*.055f));
            g.strokePath(ring,juce::PathStrokeType(i==2?2.2f:1.0f));
        }
    };
    rings();
    juce::Path sphere; sphere.addEllipse(cx-rad,cy-rad,rad*2,rad*2);
    juce::ColourGradient planet(juce::Colour(0xffd5a5ff),cx-27,cy-32,
                                juce::Colour(0xff10132c),cx+55,cy+47,true);
    planet.addColour(.28,juce::Colour(0xff9c69e6)); planet.addColour(.57,juce::Colour(0xff55358e));
    planet.addColour(.82,juce::Colour(0xff27234e));
    g.setGradientFill(planet); g.fillPath(sphere);
    g.saveState(); g.reduceClipRegion(sphere);
    for(int i=0;i<25;++i) {
        float y=cy-rad+static_cast<float>(i)*5;
        juce::Path band; band.startNewSubPath(cx-rad-10,y);
        band.cubicTo(cx-30,y+14,cx+20,y-12,cx+rad+10,y-5);
        g.setColour((i%3?cyan:ink).withAlpha(.035f+(i%4)*.012f));
        g.strokePath(band,juce::PathStrokeType(1.0f+(i%3)*1.3f));
    }
    g.restoreState();
    g.setColour(cyan.withAlpha(.28f)); g.drawEllipse(cx-rad,cy-rad,rad*2,rad*2,1.3f);
    g.saveState(); g.reduceClipRegion(0,static_cast<int>(cy+8),getWidth(),getHeight()-static_cast<int>(cy+8));
    rings(); g.restoreState();
    g.setColour(panel.withAlpha(.85f)); g.fillRoundedRectangle(12,164,getWidth()-24.0f,174,12);
    g.setColour(edge); g.drawRoundedRectangle(12,164,getWidth()-24.0f,174,12,1);
}
void GalaxyEditor::paint(juce::Graphics& g) {
    if(backdrop.isValid()) g.drawImageAt(backdrop,0,0); else g.fillAll(dark);
    g.setColour(ink); g.setFont(39.0f); g.drawText("GALAXY",24,24,300,48,juce::Justification::centredLeft);
    g.setColour(cyan); g.setFont(14.0f);
    g.drawText("DARK AMBIENT SAMPLE STUDIO",26,75,400,24,juce::Justification::centredLeft);
    g.setColour(muted); g.setFont(14.0f);
    g.drawText("Original chords, top melodies and stereo atmospheres",26,106,520,26,juce::Justification::centredLeft);
}
void GalaxyEditor::resized() {
    makeBackdrop(); int w=getWidth(), margin=24, gap=10, col=(w-2*margin-5*gap)/6;
    for(int i=0;i<6;++i) {
        int x=margin+i*(col+gap);
        fields[i].label.setBounds(x,171,col,20); fields[i].box.setBounds(x,193,col,30);
    }
    col=(w-2*margin-3*gap)/4;
    juce::Slider* sliders[]={&bpm,&density,&tension,&swing,&space,&texture,&tone,&echo};
    for(int i=0;i<8;++i) {
        int x=margin+(i%4)*(col+gap), y=231+(i/4)*51;
        sliderLabels[i].setBounds(x,y,col,20); sliders[i]->setBounds(x,y+20,col,28);
    }
    generate.setBounds(24,342,142,32); newTop.setBounds(174,342,98,32);
    loop.setBounds(284,342,110,32); lockChords.setBounds(400,342,112,32);
    play.setBounds(524,342,72,32); stop.setBounds(603,342,72,32);
    wave.setBounds(20,386,w-40,getHeight()-506);
    formatLabel.setBounds(24,getHeight()-111,105,20); format.setBounds(24,getHeight()-88,115,31);
    save.setBounds(149,getHeight()-88,110,31); midi.setBounds(268,getHeight()-88,105,31);
    drag.setBounds(388,getHeight()-101,w-412,52);
    status.setBounds(24,getHeight()-39,w-48,25);
}
void GalaxyEditor::WaveView::paint(juce::Graphics& g) {
    auto box=getLocalBounds().toFloat();
    g.setColour(panel); g.fillRoundedRectangle(box,10);
    g.setColour(edge); g.drawRoundedRectangle(box.reduced(1),10,1);
    g.setColour(muted); g.setFont(13.0f);
    g.drawText("STEREO WAVEFORM",12,4,getWidth()-24,24,juce::Justification::centredLeft);
    float top=32, bottom=getHeight()-12.0f, mid=(top+bottom)*.5f, height=(bottom-top)*.48f;
    g.setColour(edge.withAlpha(.7f));
    for(int i=0;i<=16;++i) {
        float x=12+(getWidth()-24.0f)*i/16;
        g.drawVerticalLine(static_cast<int>(x),top,bottom);
    }
    g.drawHorizontalLine(static_cast<int>(mid),12,getWidth()-12.0f);
    for(int i=0;i<256;++i) {
        float x=12+(getWidth()-24.0f)*i/255, h=values[i]*height;
        g.setColour(violet.interpolatedWith(cyan,static_cast<float>(i)/255));
        g.drawVerticalLine(static_cast<int>(x),mid-h,mid+h);
    }
}
void GalaxyEditor::DragTile::paint(juce::Graphics& g) {
    auto box=getLocalBounds().toFloat().reduced(2);
    juce::ColourGradient shade(juce::Colour(0xff3d326e),0,0,panel,0,box.getBottom(),false);
    g.setGradientFill(shade); g.fillRoundedRectangle(box,9);
    g.setColour(ready?cyan:edge); g.drawRoundedRectangle(box,9,1.4f);
    g.setColour(ready?ink:muted); g.setFont(15.0f);
    g.drawText("Drag audio to FL Studio",getLocalBounds(),juce::Justification::centred);
}
void GalaxyEditor::DragTile::mouseDrag(const juce::MouseEvent& e) {
    if(started || !ready || !file || e.getDistanceFromDragStart()<6) return;
    started=true; auto f=file();
    if(f.existsAsFile()) {
        juce::StringArray files; files.add(f.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles(files,false,this);
    }
}
juce::AudioProcessorEditor* GalaxyProcessor::createEditor() {return new GalaxyEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {return new GalaxyProcessor();}

