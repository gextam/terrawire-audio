# TERRAWIRE AUDIO

**The only voice plugin you will ever need.**

![The front panel: a spectrum analyzer each for the input and the output, key and scale, and five knobs for autotune, voice changer, robot, reverb and glitch](docs/terrawire-audio.jpg)

A real-time voice effect for Windows. Speak or sing into a microphone and it comes out tuned, deeper, higher, robotic,
spacious or broken to pieces, while two spectrum analyzers show what goes in and what comes out. It comes in three forms with the
same sound:

- **in the browser**, to try it right away: [cocojs.com/terrawire](https://cocojs.com/terrawire/);
- **the app**, which needs nothing else: choose a microphone, press RECORD, and get a WAV file;
- **the plugin**, a VST3 for Ableton Live and other music software.

**[Download for Windows](https://github.com/gextam/terrawire-audio/releases/latest)**

## The app

![The app: the same front panel, with a recording deck under it that has buttons for record, play, noise filter, feedback filter, hear myself and files, a display, and lists for the microphone and the speaker](docs/terrawire-app.jpg)

1. Download the App zip from the link above, unpack it and start `TERRAWIRE AUDIO.exe`. There is nothing to install. The
   program is not signed, so Windows may warn you the first time: choose **More info > Run anyway**.
2. Choose your **microphone** and **speaker** at the bottom right. If your audio interface has an ASIO driver, pick that: it
   has the shortest delay.
3. Turn the knobs while you speak, and press **HEAR MYSELF** to listen to the result live. Headphones are best; turn them down
   before the first time, because the app makes a quiet microphone loud. With speakers, leave **FEEDBACK FILTER** on and be quiet
   for the few seconds that the display says **LEARNING**.
4. Press **RECORD**, or the **R** key, and press it again to stop. **PLAY**, or the space bar, plays the take.
5. **Drag the take** from the display straight into a track of your music program, or press **FILES** to see it in its folder.

Takes are 24-bit stereo WAV files, called *Take 001*, *Take 002* and so on, in the folder `TERRAWIRE AUDIO` inside your
*Music* folder. The effects are already in them.

### The two filters

Both work on the microphone before the effects do.

- **NOISE FILTER** takes out fans, hiss, hum and typing. It leaves long notes alone, which filters made for calls chop up. Other
  voices in the room stay. It adds 20 to 33 ms to what you hear of yourself, nothing you would notice in a recording.
- **FEEDBACK FILTER** keeps the speakers from howling while you hear yourself. When you press HEAR MYSELF, a soft hiss of two
  or three seconds tells it what your room makes of the speakers' sound, and from then on it takes that sound out of the
  microphone. If the microphone hears no speakers, because you wear headphones, it does nothing. Should a whistle start all the
  same, it turns the speakers down at once.

The feedback filter gives you room to turn the speakers up, not without limit. When you move the microphone or change the volume
a lot, press HEAR MYSELF off and on again so that it learns the room afresh. Only headphones rule out feedback altogether.

### Loud enough by itself

Many microphones are far too quiet. The app finds out how loud your voice is and makes it as loud as speech and music usually are
online, by up to 40 dB. With a new microphone that takes two or three seconds of speaking; then the app remembers it for the
next time. A fan or other noise alone is not made louder, soft parts of a song stay soft, and a shout is held back.

| The display says | What to do |
| --- | --- |
| **LEARNING: Quiet please** | The feedback filter is getting to know the room. Wait until it is done. |
| **WHISTLE: Turn it down** | The speakers are too loud for the feedback filter, or too close to the microphone. |
| **The mic is too loud** | The sound breaks up. Move back a little, or lower the input volume under *Settings > System > Sound*. |
| **Mic blocked by Windows** | Open *Settings > Privacy & security > Microphone* and let desktop apps use it. |
| **This mic is silent** | It sends nothing at all. Check for a mute key, or choose another microphone. |
| **The mic is unplugged** | Plug it back in: the app picks it up by itself. A take that was running has been saved. |
| **Another app uses it** | Close the program that has taken the microphone for itself. |
| **ASIO device is missing** | Its driver does not answer: nothing is connected to it, or another program has taken it. Choose another. |
| **001, 2 gaps** | Sound was lost while recording. Close other busy programs and try again. |

## The controls

The sound passes the knobs from left to right.

| Control | Range | What it does |
| --- | --- | --- |
| **Autotune** | 0 to 100 | Pulls your voice to the nearest note. Low is gentle, 100 snaps instantly. |
| **Key** and **Scale** | 12 keys, 9 scales | The notes autotune and the robot may use. *Chromatic* allows every note. |
| **Voice Changer** | -10 to +10 | -10 is a very deep male voice, 0 is you, +10 a high female one. Each step is one semitone, and the size of the throat and mouth changes along with the pitch. |
| **Robot** | 0 to 100 | Swaps your vocal cords for a machine. It holds one note while you speak and follows the tune when you sing. |
| **Reverb** | 0 to 100 | From a small room to a cathedral. |
| **Glitch** | 0 to 100 | Stutters, reversals, tape stops, octave jumps, chopping and bit-crushing, in time with the song. The same bar glitches the same way every time. |

- **Turn a knob:** drag up or down, or use the mouse wheel. Hold **Shift** for fine steps. Double-click to go back to 0.
- **Choose a key or scale:** click the display, or turn the mouse wheel over it.
- With every knob at 0 the effects change nothing.

## The plugin

### Install

1. Download the VST3 zip from the link above and unpack it.
2. Copy the whole `TERRAWIRE AUDIO.vst3` folder to `C:\Program Files\Common Files\VST3`.
3. Rescan plugins in your music software. In Ableton Live 10.1 or newer that is **Preferences > Plug-Ins > Rescan**, with
   *Use VST3 Plug-In System Folders* switched on.

Live 9 cannot load VST3. For that, [build the VST2 version](#build-it-yourself).

### Record your voice with the effects on, in Ableton Live

1. Put the plugin on an audio track, set *Audio From* to your microphone and *Monitor* to **In**. Wear headphones, or the
   speakers will howl.
2. Make a second audio track. Set its *Audio From* to the first track and **Post FX**, and its *Monitor* to **Off**.
3. Arm the second track and record. The finished sound is what lands in the clip.

You can also put the plugin on the track you record on. Live then keeps your plain voice and adds the effects on playback,
so you can change your mind later.

### If something is wrong

| What happens | What to do |
| --- | --- |
| INPUT stays dark | Your microphone is not reaching the plugin. Check *Audio From*, *Monitor* and the input settings of your audio interface. |
| You are too quiet | The plugin leaves the volume to your music software. Turn up the gain on your audio interface, or the clip or track. |
| You hear yourself late | The plugin adds 11.6 ms. The rest comes from the audio driver: use your interface's **ASIO** driver with a buffer of 128 or 256 samples. |
| The recording is choppy | Usually the microphone and the speakers are two separate devices. Use one audio interface for both, or set your software to the sample rate the microphone runs at in Windows. |
| Autotune picks the wrong notes | Set *Key* and *Scale* to match the song. |

## Build it yourself

You need Visual Studio 2019 or newer with C++, and CMake 3.22 or newer.

```bat
git clone https://github.com/gextam/terrawire-audio.git
cd terrawire-audio
git clone --depth 1 --branch 8.0.15 https://github.com/juce-framework/JUCE.git
build.bat
```

This runs the tests and puts everything in `release`: the app (`.exe`), the VST3 folder, and `TERRAWIRE AUDIO.dll`, the VST2
for Live 9. Copy the DLL to the VST folder set in Live's preferences. The VST2 is not offered as a download because Steinberg no longer
licenses that format.

### The browser version

![The browser version: the same front panel and deck, with a button to download the take](docs/terrawire-web.jpg)

`web\build.bat` makes the app as a web page: the same front panel, knobs, noise filter, loudness and recording, without the
feedback filter and without ASIO. It needs [Emscripten](https://emscripten.org) 4 or newer; set `EMSDK` to its folder. The page
is then in `release\web`, and any web server can hand it out as it is. Browsers give the microphone only to pages with an
`https` address, or from your own computer. To try it out:

```bat
cd release\web
python -m http.server 8080
```

Then open `http://localhost:8080`. Everything happens inside the page: no sound is sent anywhere. The same page is online at
[cocojs.com/terrawire](https://cocojs.com/terrawire/).

| Folder | Contents |
| --- | --- |
| `engine/` | The sound and its analysis, in plain C++17 with no framework |
| `plugin/` | The JUCE plugin and its window |
| `app/` | The app: microphone, filters, speaker, recording, and the deck under the front panel |
| `web/` | The browser version: the page, and the few lines of C++ that join the parts of the app for it |
| `third_party/` | [RNNoise](https://github.com/xiph/rnnoise), which tells voice from noise |
| `skin/` | The Blender scripts that model and render the front panel, the deck and the icon |
| `tests/` | Checks of the sound, the app and the finished plugins, plus tools to run a WAV file through the engine |
| `vst2/` | The VST 2.4 interface, written for this project from its published layout |

## How it works

- **Pitch** is read every 3 ms by comparing the voice with delayed copies of itself.
- **Autotune and the voice changer** are one step: the voice is cut into grains, one per vibration of the vocal cords, which
  are played back closer together or further apart, and faster or slower.
- **The robot** is a 28-band vocoder driven by a pulse train that shares the voice's pitch.
- **The reverb** is a network of 16 delays that feed each other.
- **The analyzers** sort the sound into 15 bands from 37 Hz to 20 kHz. Each row is 4 dB, and high notes get a small lift because
  every voice is softer there.
- **The app** runs at the pace of the microphone and keeps half a second in hand, so a recording has no holes in it. A speaker
  on another device has its own clock; what you hear is stretched by a few millionths to match, and the recording is not
  touched. It asks Windows for the untouched sound of the microphone, without the noise suppression meant for calls.
- **The noise filter** combines RNNoise, a small neural network trained on speech, with a second opinion that recognises long
  notes.
- **The loudness** is measured the way broadcasters do it (ITU-R BS.1770), over the last ten seconds in which somebody spoke or
  sang. The noise filter's network tells when that is. The voice is then made louder, never softer, until it comes to
  about -15 LUFS, and held back where it would otherwise get within 1 dB of the limit.
- **The feedback filter** knows what it sends to the speakers. It divides what comes back by that, frequency by frequency, which
  gives the room's own sound, and then subtracts the speakers from the microphone. It also follows the drift between the
  clocks of two devices to a fraction of a sample, because half a sample too late would already spoil the result.
- **The browser version** is the same C++, compiled to WebAssembly. Web pages usually let the speaker set the pace and lose a
  little sound whenever the clocks of the two devices have drifted apart. This one works in a thread of its own, at the pace of the
  microphone, like the app: a take holds every sample, even while the page itself is stuck.

## Tested with

The app has been used on Windows 11 with a laptop's own microphone and with a Focusrite Scarlett 6i6, through Windows and
through ASIO, and takes have been dragged from it into Ableton Live 9.5. The noise filter has been tried on that laptop's
microphone and on recordings of real singing, the automatic loudness on recordings of 72 people. The feedback filter has been
tried in simulated rooms and, in real time, on a virtual loudspeaker, but not yet with real loudspeakers in a real room: turn
them up slowly the first time. The VST2 has been used in Live 9.5, before it got its spectrum analyzers. The VST3 passes the
same automatic tests in a plugin host, but has not been tried in a DAW yet. The browser version has been tested in Chrome 151
and Edge 159 on Windows 11, but not in Firefox, in Safari or on a phone. Hearing yourself there comes about a tenth of a second
late. Reports are welcome under [Issues](https://github.com/gextam/terrawire-audio/issues).

## Licence

[GNU AGPL v3](LICENSE), which building on the free version of [JUCE](https://juce.com) requires. Parts by others are listed in
[THIRD-PARTY.md](THIRD-PARTY.md). VST is a trademark of Steinberg Media Technologies GmbH. ASIO is a trademark and software of
Steinberg Media Technologies GmbH. Ableton and Live are trademarks of
Ableton AG. This project is not connected with either company.
