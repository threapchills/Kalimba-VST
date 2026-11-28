# Kalimba Engine

A physically modelled instrument: one shared timbre, and tines you pull to send single notes off on paths of their own.
Nothing is sampled. Tuned to 12-tone equal temperament, A = 440 Hz.

## Download

Each push to `main` builds the Windows VST3 on GitHub Actions and publishes it under **Releases**.
Unzip and follow `INSTALL.txt`.

## How it is put together

| Path | What it is |
| --- | --- |
| `Source/KalimbaEngine.h` | The sound engine in C++, header only |
| `ui/engine.js` | The same engine in JavaScript, used by the browser prototype |
| `ui/index.html` | The interface, shared by the browser prototype and the plugin window |
| `Source/PluginProcessor.*` | Parameters, MIDI, saved state |
| `Source/PluginEditor.*` | The plugin window: a web view showing `ui/index.html`, with a small bridge to C++ |
| `tests/` | Renders fixed scenarios with both engines and fails if they differ |

Signal chain: exciter, resonator (up to 8 modes per voice), body (8 modes, shared or one per note), buzz, drive, reverb.

Every universal control is a host parameter. Tine pulls are saved with the project; the `Tine Pull Scale` parameter scales all of them at once.

The window is one fixed 1000 x 582 design that scales as a whole: a bar with the preset selector, tines radiating from the sun, the signal chain as eight foldable rows, and a readout line. On Windows the plugin hands keyboard focus back to the host after every click (`Source/HostFocus.cpp`), so FL Studio keeps sending it the MIDI keyboard.

## Building locally

Windows: Visual Studio 2022 with C++, CMake, and the WebView2 SDK NuGet package (see `.github/workflows/build.yml`).

    cmake -B build -A x64
    cmake --build build --config Release

Built with [JUCE](https://juce.com) 8, which is free for personal use and has its own licence terms for commercial releases.
