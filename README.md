# TOXN

An 808 sound design synth by McEastlandAudio, in the same family as HITT and CKT. Play it from a MIDI clip and it starts as a clean 808, then the tearout engine tears it up.

![TOXN](docs/screenshots/toxn-main.png)

- **808:** sine, triangle, square, saw or FM, with a pitch drop, click and a clean sub underneath. 808 DECAY fades each note like a classic 808; HOLD NOTE holds for as long as the MIDI note. BODY fills in the low mids so the 808 sounds full instead of hollow, without touching the sub. MONO glides between overlapping notes; POLY plays up to 8 at once. GLIDE MODE: OVERLAP slides only when notes overlap, ALWAYS slides into every note; GLIDE CURVE picks SMOOTH, LINEAR or SWOOP (hangs, then dives).
- **LAYER:** a tearout layer that plays with the 808 and only feeds the mangler, so the sub stays clean. FM: pick a ratio, then set FM and FEEDBACK from a smooth growl to a buzzing saw to a tear. WAVETABLE: six original tables (GRIND, VOCAL, FOLD, PULSE, METAL, RESO SAW), with POSITION and WARP; LOAD your own WAV (2048-sample waves, or a single cycle) or drop it on the panel, and it is saved with your set and your presets. MOVE (through SHAPE in the matrix) and GROWL push it further. UNISON stacks up to 7 detuned copies and SPREAD spreads them wide, while the low end stays mono. NOISE adds rumble or hiss (COLOR) that goes into the mangler.
- **GRIT:** three distortion stages (fold, clip, bitcrush, tube, rectify and more), in a row, side by side, or as BANDS with a different type on the lows, mids and highs. LOW END keeps the sub clean underneath.
- **FILTER:** a resonant drive filter: low-pass, band-pass, high-pass or notch, with key follow.
- **TALK:** formant and comb filters that make the bass speak. Drag the TALK PAD to play the vowels. DRIVE pushes the sound again after the mouths, so the vowels come out thick instead of thin.
- **MOVE:** a wobble you draw in the lane, in time with your track, plus **MOVE 2**, a second synced wobble with its own rate and wave (sine, triangle, saws, square, random), so wobble and talk can move separately. The **mod matrix**: MOVE, MOVE 2, a MOD ENV, VELOCITY and your **mod wheel** (WHEEL, which works with MOVE off) can each push the pitch, SHAPE (FM depth on the FM wave), FILTER, GROWL, GRIT, VOWEL and COMB, and MOVE can chop the volume. Drag a cell up or down. WHEEL>ENV lets the mod wheel deepen or fade the ENV row. Every factory preset has the wheel set up: on an 808 it adds edge, on a tearout sound it pushes GROWL.
- **SQUASH:** OTT-style three-band squashing. Loud parts come down, quiet parts come up, and it gives the level back, so the growl gets dense without getting quieter.
- **SAMPLE:** your own sound as a layer. LOAD a WAV, AIFF, FLAC, OGG or MP3 (or drop one on the panel) and it plays with every note beside the 808: CLEAN keeps it untouched, MANGLE sends it through the chain. It follows your notes from its ROOT, or stays FIXED; ONE-SHOT lets it ring out, HOLD stops it with the key. LEVEL, TUNE, START and LOW CUT shape it. The sound is saved inside your Live set, so it comes back even if the file moves.
- **PRINT:** bounces the sound into a new layer that plays from your notes, so the whole chain can mangle it again.
- **MANGLE:** one big knob that pushes every module at once.
- **GROWL:** one fader beside MANGLE. It opens a mouth from U to O to A, pushes the LAYER's FM and drives it, all in tune. Ride it, or send MOVE to it.
- **MACROS:** press MACROS above the display. Four macro knobs, each turning up to eight others at once, each with its own depth (drag the bar; double-click resets it). Right-click any knob and pick Assign to Macro. They start set up as GROWL, MANGLE, TALK and TONE, and MIDI learn like any knob, so they sit well on an S49.
- **DRAG:** bottom right. Play something, then drag the chip into Live and it drops what you just played as a WAV clip: from the first note until it rings out, up to 30 seconds. The files stay in Music/McEastlandAudio/TOXN Bounces so your sets never lose them. Right-click it to save a copy somewhere else or open the folder.
- **S49 and other controllers:** the eight most important controls come first, so a controller that follows the plugin lands on GROWL, MANGLE, VOWEL, CUTOFF, LAYER FM, GRIT 1 DRIVE, SQUASH and DROP. Right-click any control to MIDI learn it; the mapping is saved with your set. See INSTALL.md.

## Your look

- **COLOR**, bottom right: Lava Red, Acid Lime or Chrome.
- **Analyzer**, top right of the display: WAVE (one hit of the 808 with its pitch drop), HEAT (spectrum bars), PRISM (before and after the chain) or WATERFALL (the last few seconds).

- **KEYS**, bottom left: drops an on-screen keyboard down under TOXN, five octaves from C0 (Ableton's naming). Click to play, lower on a key to play harder; notes from your MIDI clip light up. - and + move it an octave.

All three are saved with your Live set, so each TOXN on each track keeps its own.

VST3 and standalone on Mac and Windows, Audio Unit on Mac. Every control can be automated.

## Presets, snapshots, undo

26 factory presets: Init, a clean 808 bank (Classic Boom, Deep Sub, Short Punchy, Knock, Long Glide, Square Bounce, Distorted Trap, FM Growl 808) and a tearout bank (Gutter Talk, Wobble Mouth, Riddim Chop, Laser Zap, Metal Growl, Screech Pit, Rectified Rage, Yoi Growl, Tearout Stack, Band Shred, Wah Ride, Filter Yoi, FM Snarl, Wide Snarl, Double Wob, Hiss Rip, Notch Yoi). Save your own with SAVE (your macros and your own wavetable go in the preset too), use four snapshots A to D, and UNDO and REDO.

To turn your own presets into factory presets: `python3 tools/preset_to_factory.py "My Preset.toxnpreset"` prints the line for Source/Presets.h, with only what differs from the defaults (and your macros, if you changed them). Saved presets live in ~/Library/Audio/Presets/McEastlandAudio/TOXN on Mac and %APPDATA%\McEastlandAudio\TOXN\Presets on Windows.

**RANDOM** rolls a fresh tearout patch from scratch: a layer, distortion, filter, talk, a drawn wobble and squash, each picked from ranges that stay musical. TOXN plays each roll quietly to itself first and throws away anything silent or just noise. Your voice mode, glide, bend, tuning, output and SAMPLE stay as they are, and UNDO takes a roll back. Right-click RANDOM for a clean 808 instead, or to vary a factory preset (the old ROLL).

## Building

Needs CMake 3.22+ and a C++20 compiler. JUCE 8.0.10 is downloaded automatically (or pass `-DJUCE_SOURCE_DIR=/path/to/JUCE`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Tests:

- `ToxnDspTests`: the sound engine (pitch drop, glide, every module, PRINT layers, stability at extreme settings).
- `ToxnHostTest path/to/TOXN.vst3`: loads the VST3 the way a DAW does, plays MIDI, automates it, saves and reloads it with a print, color, analyzer and keyboard, macros and your own wavetable, opens an older set with the new controls at their defaults, and opens the screen.
- `ToxnFeatureTest` (Linux, under a display): RANDOM, SAMPLE and DRAG against the real processor and window.
- `ToxnUiPreview path/to/TOXN.vst3 [seconds] [width] ["Param=0..1" ...] [theme=0..2] [analyzer=0..3] [module=0..8] [keys=1] [print=1] [shot=file.png]`: opens the screen with a bass line playing.

Installers are built on GitHub Actions: every push runs the Linux build and tests; press **Run workflow** on the Actions tab for the Mac .pkg and Windows .exe. See INSTALL.md for installing.
