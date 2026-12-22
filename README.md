# Galaxy

Galaxy is a Windows x64 VST3 sample generator for dark boom-bap-inspired chords and top melodies. It synthesizes its own stereo audio and can export MIDI for use with other instruments.

## What changed

- Four moods use minor, extended, diminished, suspended and borrowed harmonies, with smooth upper-voice movement.
- Recurring two-bar motifs, answering phrases, syncopated chord attacks, swing, rests and chromatic approaches give the melody a recognizable shape.
- Choose dark piano, dark bells, dark pads or a layered combination. These are synthesized instruments. No commercial recordings or artist samples are included.
- Adjust granulation, reverb, echo and brightness. Granulation uses overlapping windowed grains. Reverb and echo are generated locally.
- Audio is rendered in the background. The galaxy artwork is cached when the window changes size.

The musical design draws on general boom-bap practices such as jazz harmony, swing and sample-based phrasing. Background reading includes [Native Instruments](https://www.native-instruments.com/blogs/blog/what-is-boom-bap), [RouteNote](https://create.routenote.com/blog/how-to-make-boom-bap-hip-hop/) and [CMU's granular synthesis overview](https://www.cs.cmu.edu/~15322/book/ch10/03.html). The generator does not reproduce particular recordings.

## Use in FL Studio

1. Open Galaxy in the Channel Rack.
2. Select a key, scale, bars, mood, voicing and sound. Try **Phrygian noir**, **Extended jazz** and **Piano + bells + pads**.
3. Set tempo, top density, tension and swing. Start with moderate granulation and reverb, then adjust brightness and echo to taste.
4. Click **Generate audio** and wait for the status to say ready. **New top** changes the melody over the same chords. **Lock chords** preserves the chord pattern on the next generation.
5. Press **Play** to audition. If the host suspends silent instruments, start the FL transport or turn off Smart disable for the channel.
6. Select MP3 or WAV and drag the audio tile to the Playlist. If dragging is unsupported, use **Save audio** and drag the saved file from Explorer.
7. Set the FL project tempo to the displayed BPM for a loop. **Save MIDI** exports chord and top tracks for other instruments. Import the tracks into the instruments you want to use.

**Loop audio** creates a bar-length loop. Turn it off for a sample with a fade and reverb tail. WAV is 44.1 kHz stereo 24-bit. MP3 requires Windows Media Foundation. If it is unavailable, use WAV. Some Windows editions may need the Media Feature Pack.

## Upload and build on GitHub

1. Extract the source ZIP using **Extract All**. No password is required.
2. Open the extracted Galaxy folder containing CMakeLists.txt.
3. Upload its contents to the repository root, including Source, Tests and .github. Commit the files.
4. If Actions is empty, choose **Add file > Create new file**. Name it .github/workflows/windows-build.yml and paste the contents of the supplied workflow file. Commit it.
5. Open **Actions > Windows VST3 Build**. Select the newest run or choose **Run workflow**.
6. After a successful run, download **Galaxy-Windows-x64** from Artifacts. Extract the downloaded ZIP and any ZIP inside it.

The source ZIP contains code. The Actions artifact contains the compiled plugin after a successful build. If the build fails, open the failed Build step and copy the first compiler error and nearby lines.

## Install

1. Copy the complete Galaxy.vst3 bundle to C:\\Program Files\\Common Files\\VST3\\.
2. In FL Studio choose **Options > Manage plugins** or **Options > File settings > Manage plugins**.
3. Click **Find installed plugins**. Rescan previously verified plugins when updating.

## Build locally

Install Visual Studio 2022 with Desktop development with C++, the Windows SDK, CMake 3.22 or later, and Git. From the project folder run

~~~powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

The bundle is under build/Galaxy_artefacts/Release/VST3/. CMake downloads JUCE 8.0.6 during configuration. JUCE is separately licensed. Review its licensing terms before distributing the plugin.

## Verification

The tests cover deterministic musical generation, note bounds, sound rendering, normalization and cancellation. Verify scanning, playback, export, dragging and project recall in FL Studio. Windows Media Foundation availability and host drag behavior depend on the machine.
