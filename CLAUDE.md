# Kalymba (working title until now: Kalimba Engine)

Handover brief for whoever picks this project up next. Read it before changing anything.

## What this is

A physically modelled instrument plugin (VST3 + standalone, Windows) by Mike Whyle (ThreapChills), built for FL Studio.
One shared timbre is set by the panel. Each tine can be pulled outward to send that note off on a random path away from it
(inspired by Synplant). Right-click a pulled tine to plant its timbre as the new shared timbre. Nothing is sampled.
Tuning is 12-tone equal temperament, A = 440 Hz, and must stay that way by default.

Mike uses it in his own music and will give it away free as a showcase of his creative-technologist work.
The new name is **Kalymba**, with a y. (Oddity was considered and dropped: a synth of that name already exists.)
The rename has not been done yet (see Open work).

## Layout of the repo

| Path | Role |
| --- | --- |
| `Source/KalimbaEngine.h` | Sound engine, C++, header only. The plugin uses this. |
| `ui/engine.js` | The same engine in JavaScript, used by the browser prototype. |
| `ui/index.html` | The whole interface: one fixed 1000 x 582 design, scaled as a piece. Shared by browser and plugin. |
| `ui/worklet.js` | Browser-only audio worklet wrapper. |
| `Source/PluginProcessor.*` | Host parameters (APVTS), MIDI, saved state, tine storage. |
| `Source/PluginEditor.*` | Plugin window: a JUCE WebBrowserComponent showing `ui/index.html`, plus the JS-to-C++ bridge. |
| `Source/HostFocus.cpp` | Windows: hands keyboard focus back to the host after each click. |
| `tests/` | Renders fixed scenarios with both engines; they must match. |
| `.github/workflows/build.yml` | Builds the Windows VST3, runs pluginval, publishes a release. |
| `site/` | Landing page (kalymba.mikewhyle.com): `index.html`, `CNAME`, screenshot, audio clips, fonts. |
| `.github/workflows/pages.yml` | Publishes `site/` plus a playable copy of `ui/` (at `/play/`) to the `gh-pages` branch. |

Signal chain: exciter -> resonator (up to 8 modes per voice) <-> body (8 modes, shared or one per note) -> buzz -> drive -> reverb.
"World" controls rewrite the physics (overtone law, which partials the air damps, pitch bend with loudness).

## Rules that must hold

1. **The two engines stay identical.** Any DSP change goes into `ui/engine.js` and `Source/KalimbaEngine.h` together.
   `tests/parity.*` renders four scenarios with each and CI fails if they differ by more than 1e-4. Add a scenario when you add a feature.
2. **`ui/index.html` contains no non-ASCII characters in its script** (they are written as `\uXXXX`), and the editor serves it as UTF-8.
3. **Every universal control is a host parameter**, declared once in `paramTable()` in `KalimbaEngine.h`. The same key is used
   in the engine, the APVTS and the page. Add a parameter in all three, plus the knob in `SECTIONS` in `index.html`.
4. **Tine pulls are not host parameters.** They live in plugin state (`TINES` node) as amount + seed per note.
   `mutate()` turns a base patch, an amount and a seed into that note's patch; it exists in both engines and must match.
5. **Pitch, reverb, buzz and volume are never randomised** by a pull, so pulled notes stay in tune and in the same room.
6. **No scrolling in the plugin window.** Everything fits one screen; sections fold. Controls must all be usable; no decoration for its own sake.
7. Copy in the interface: plain, direct sentences. No em dashes.

## Build and test

```
# engine parity (any OS with g++ and node)
g++ -std=c++17 -O2 -o parity tests/parity.cpp
cd tests && for s in 0 1 2 3; do ../parity $s cpp$s.raw; node parity.js $s js$s.raw; done && node compare.js

# Linux test build (needs JUCE's X11 deps and libwebkit2gtk-4.1-dev)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target KalimbaEngine_VST3 KalimbaEngine_Standalone
```

Windows builds happen in CI: every push to `main` builds, validates with pluginval (strictness 5) and publishes a release
`build-N` with `KalimbaEngine-Windows.zip`. Put `[skip ci]` in the commit message for changes that need no new build.
Set the environment variable `KALIMBA_TRACE=1` to log every call the page makes into C++.

The browser prototype is `ui/index.html` served over HTTP; it runs the JS engine and needs no build.

The landing page is plain HTML in `site/`. A push that touches `site/` or `ui/` republishes it; pushes that touch only `site/`
or Markdown do not rebuild the plugin. GitHub Pages serves the `gh-pages` branch; the custom domain is in `site/CNAME`,
matching Mike's other sites (slumbr., tarot., portfolio.mikewhyle.com). The page embeds the live instrument from `/play/`.
The audio clips in `site/assets/audio/` were rendered offline from factory presets with the JS engine.

## What has and has not been verified

- Verified by tests: engine parity; pitch within about 1 cent; stability under randomised stress; a planted timbre is identical to the pulled tine.
- Verified on Windows in CI: the plugin builds and passes pluginval, including opening the editor.
- Verified by Mike in FL Studio (build 3): it loads, plays, sounds right, and the MIDI keyboard keeps working after the focus fix.
- **Not yet verified:** rigorous play from a MIDI controller (see checklist), build 4's right-click menu inside FL Studio,
  automation recording, behaviour at sample rates other than 44.1/48 kHz, hosts other than FL Studio.

## Open work, in the order Mike asked for it

1. **MIDI controller edge cases.** Mike tests first and reports. Checklist: velocity curve across the range; fast repeated notes
   and trills (voice stealing, 16 voices); sustain pedal with Let ring on and off; pitch wheel (+/- 2 semitones) and its return to
   centre; notes held while a preset changes; notes held while a tine is pulled; Bow exciter note-offs; All octaves vs This octave
   from the keyboard; knob linking via Tools > Last tweaked > Link to controller; automation clips; project save and reload;
   two instances at once; CPU with long reverb and 16 voices.
2. **Rename to Kalymba.** `PRODUCT_NAME` and project name in `CMakeLists.txt`; `getName()`; the title in `index.html`; `README.md`;
   `INSTALL.txt`; artefact and zip names in the workflow; the WebView user-data folder name in `PluginEditor.cpp`.
   If the zip is renamed, update the two download links in `site/index.html`; the `sed` in `pages.yml` can then go.
   Changing `PRODUCT_NAME` or `PLUGIN_CODE` makes hosts treat it as a new plugin; Mike has said that is fine.
   Internal identifiers (`KalimbaEngine`, `kal::`) can stay.
3. **Credit in the plugin.** Mike's name and a link in the top bar. Ask him for the exact wording and URL.
4. **Release polish.** README with a screenshot and a short audio demo; a LICENSE file; check the JUCE 8 EULA
   (free Starter tier up to USD 20,000 annual revenue, or AGPLv3).
5. **Landing page for Kalymba.** Built (19 Dec 2026) in `site/`. Still open: Mike's own audio demo from FL Studio if he wants one,
   his preferred credit wording, and a card for it on his portfolio.
6. **Case study for his portfolio** (portfolio.mikewhyle.com): idea, prototype-first method, the parity test, the tine-pull gesture, the result.
7. Ideas raised and parked: a Mac build (unsigned plugins need an extra step from users); a dark panel variant; user-saved presets;
   real measured mbira tunings as an option.

## How Mike likes to work

Ship something he can try, then iterate. Say plainly what was tested and what was not. Ask before removing or re-pointing
anything he has built. He reinstalls the VST3 by hand after each build, so tell him when a new release is ready.
