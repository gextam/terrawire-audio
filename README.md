# TERRAWIRE AUDIO

**The only voice plugin you will ever need.**

![The front panel: live input and output waveforms, key and scale, and five knobs for autotune, voice changer, robot, reverb and glitch](docs/terrawire-audio.jpg)

A real-time voice effect for Ableton Live and other music software on Windows. Speak or sing into a microphone and it
comes out tuned, deeper, higher, robotic, spacious or broken to pieces, while you watch both waveforms.

**[Download the VST3 for Windows](https://github.com/gextam/terrawire-audio/releases/latest)**

## Quick guide

### Install

1. Download the zip from the link above and unpack it.
2. Copy the whole `TERRAWIRE AUDIO.vst3` folder to `C:\Program Files\Common Files\VST3`.
3. Rescan plugins in your music software. In Ableton Live 10.1 or newer that is **Preferences > Plug-Ins > Rescan**, with
   *Use VST3 Plug-In System Folders* switched on.

Live 9 cannot load VST3. For that, [build the VST2 version](#build-it-yourself).

### The controls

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
- With every knob at 0 the sound passes through untouched.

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
| INPUT stays flat | Your microphone is not reaching the plugin. Check *Audio From*, *Monitor* and the input settings of your audio interface. |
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

This runs the tests and puts both versions in `release`: the VST3 folder, and `TERRAWIRE AUDIO.dll`, the VST2 for Live 9.
Copy the DLL to the VST folder set in Live's preferences. The VST2 is not offered as a download because Steinberg no longer
licenses that format.

| Folder | Contents |
| --- | --- |
| `engine/` | The sound, in plain C++17 with no framework |
| `plugin/` | The JUCE plugin and its window |
| `skin/` | The Blender script that models and renders the front panel |
| `tests/` | Checks of the sound and of the finished plugins, plus tools to run a WAV file through the engine |
| `vst2/` | The VST 2.4 interface, written for this project from its published layout |

## How it works

- **Pitch** is read every 3 ms by comparing the voice with delayed copies of itself.
- **Autotune and the voice changer** are one step: the voice is cut into grains, one per vibration of the vocal cords, which
  are played back closer together or further apart, and faster or slower.
- **The robot** is a 28-band vocoder driven by a pulse train that shares the voice's pitch.
- **The reverb** is a network of 16 delays that feed each other.

## Tested with

The VST2 has been used in Ableton Live 9.5. The VST3 passes the same automatic tests in a plugin host, but has not been
tried in a DAW yet: reports are welcome under [Issues](https://github.com/gextam/terrawire-audio/issues).

## Licence

[GNU AGPL v3](LICENSE), which building on the free version of [JUCE](https://juce.com) requires. Parts by others are listed in
[THIRD-PARTY.md](THIRD-PARTY.md). VST is a trademark of Steinberg Media Technologies GmbH. Ableton and Live are trademarks of
Ableton AG. This project is not connected with either company.
