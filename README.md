# TOXN

An 808 sound design synth by McEastlandAudio, in the same family as HITT and CKT. Play it from a MIDI clip and it starts as a clean 808, then the tearout engine tears it up.

- **808:** sine, triangle, square, saw or FM, with a pitch drop, click and a clean sub underneath. 808 DECAY fades each note like a classic 808; HOLD NOTE holds for as long as the MIDI note. MONO glides between overlapping notes; POLY plays up to 8 at once.
- **LAYER:** a tearout FM layer that plays with the 808 and only feeds the mangler, so the sub stays clean. Pick a ratio, then set FM and FEEDBACK from a smooth growl to a buzzing saw to a tear. MOVE (through SHAPE in the matrix) and GROWL push it further. UNISON stacks up to 7 detuned copies and SPREAD spreads them wide, while the low end stays mono. NOISE adds rumble or hiss (COLOR) that goes into the mangler.
- **GRIT:** three distortion stages (fold, clip, bitcrush, tube, rectify and more), in a row, side by side, or as BANDS with a different type on the lows, mids and highs. LOW END keeps the sub clean underneath.
- **FILTER:** a resonant drive filter: low-pass, band-pass, high-pass or notch, with key follow.
- **TALK:** formant and comb filters that make the bass speak. Drag the TALK PAD to play the vowels. DRIVE pushes the sound again after the mouths, so the vowels come out thick instead of thin.
- **MOVE:** a wobble you draw in the lane, in time with your track, plus **MOVE 2**, a second synced wobble with its own rate and wave (sine, triangle, saws, square, random), so wobble and talk can move separately. The **mod matrix**: MOVE, MOVE 2, a MOD ENV and VELOCITY can each push the pitch, SHAPE (FM depth on the FM wave), FILTER, GROWL, GRIT, VOWEL and COMB, and MOVE can chop the volume. Drag a cell up or down.
- **SQUASH:** OTT-style three-band squashing. Loud parts come down, quiet parts come up, and it gives the level back, so the growl gets dense without getting quieter.
- **PRINT:** bounces the sound into a new layer that plays from your notes, so the whole chain can mangle it again.
- **MANGLE:** one big knob that pushes every module at once.
- **GROWL:** one fader beside MANGLE. It opens a mouth from U to O to A, pushes the LAYER's FM and drives it, all in tune. Ride it, or send MOVE to it.
- **S49 and other controllers:** the eight most important controls come first, so a controller that follows the plugin lands on GROWL, MANGLE, VOWEL, CUTOFF, LAYER FM, GRIT 1 DRIVE, SQUASH and DROP. Right-click any control to MIDI learn it; the mapping is saved with your set. See INSTALL.md.

## Your look

- **COLOR**, bottom right: Lava Red, Acid Lime or Chrome.
- **Analyzer**, top right of the display: WAVE (one hit of the 808 with its pitch drop), HEAT (spectrum bars), PRISM (before and after the chain) or WATERFALL (the last few seconds).

- **KEYS**, bottom left: drops an on-screen keyboard down under TOXN, five octaves from C0 (Ableton's naming). Click to play, lower on a key to play harder; notes from your MIDI clip light up. - and + move it an octave.

All three are saved with your Live set, so each TOXN on each track keeps its own.

VST3 and standalone on Mac and Windows, Audio Unit on Mac. Every control can be automated.

## Presets, snapshots, undo

22 factory presets: Init, a clean 808 bank (Classic Boom, Deep Sub, Short Punchy, Knock, Long Glide, Square Bounce, Distorted Trap, FM Growl 808) and a tearout bank (Gutter Talk, Wobble Mouth, Riddim Chop, Laser Zap, Metal Growl, Screech Pit, Rectified Rage, Yoi Growl, Tearout Stack, Band Shred, Wah Ride, Filter Yoi, FM Snarl). Save your own with SAVE, press **ROLL** for a fresh idea, use four snapshots A to D, and UNDO and REDO.

## Building

Needs CMake 3.22+ and a C++20 compiler. JUCE 8.0.10 is downloaded automatically (or pass `-DJUCE_SOURCE_DIR=/path/to/JUCE`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Tests:

- `ToxnDspTests`: the sound engine (pitch drop, glide, every module, PRINT layers, stability at extreme settings).
- `ToxnHostTest path/to/TOXN.vst3`: loads the VST3 the way a DAW does, plays MIDI, automates it, saves and reloads it with a print, color, analyzer and keyboard, and opens the screen.
- `ToxnUiPreview path/to/TOXN.vst3 [seconds] [width] ["Param=0..1" ...] [theme=0..2] [analyzer=0..3] [module=0..5] [keys=1] [print=1] [shot=file.png]`: opens the screen with a bass line playing.

Installers are built on GitHub Actions: every push runs the Linux build and tests; press **Run workflow** on the Actions tab for the Mac .pkg and Windows .exe. See INSTALL.md for installing.
