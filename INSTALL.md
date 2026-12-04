# Installing TOXN

TOXN is an 808 sound design synth by McEastlandAudio, with a tearout engine for growls, talking wobbles and screeches. It's an instrument you play from MIDI. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of TOXN isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **TOXN-0.4.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about TOXN-0.4.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **TOXN app:** runs on its own, in Applications

## Windows (10 or 11, 64-bit)

1. Double-click **TOXN-0.4.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. TOXN is in the Browser under **Plug-Ins > VST3 > McEastlandAudio**. Drag it onto an empty MIDI track, or onto a MIDI track's device area. It's an instrument, so it goes where a synth would.

In Logic or GarageBand, TOXN is under **Instruments > AU Instruments > McEastlandAudio**.

## Your first 808 in Ableton

1. Draw a MIDI clip on TOXN's track and add some low notes, around C1 to C2.
2. Press play. You hear a clean 808. Pick a preset from the bank (the 808 ones are clean, the TEAROUT ones are mangled), or turn **MANGLE** up.
3. In MONO, overlap two notes in the clip and the 808 glides between them.
4. Press **PRINT** to bounce the sound into a new layer, switch on **PLAY PRINT**, and the modules mangle the print again.

5. Press **RANDOM** (next to SAVE) for a brand new tearout patch. Don't like it? Press it again, or UNDO.
6. Click **SAMPLE** in the chain, then **LOAD** (or drop an audio file on the panel). Your sound now plays with every note beside the 808.
7. Play a phrase, then drag the **DRAG** chip at the bottom right onto an audio track in Live. What you just played drops in as a WAV clip.

Pick your **COLOR** at the bottom right and your analyzer at the top right of the display. Click **KEYS** at the bottom left for an on-screen keyboard to try sounds with the mouse. All of these are saved with your set.

## Play it from your Komplete Kontrol S49 in Live

TOXN lists its eight most important controls first, so the first page of knobs on a controller that follows the plugin lands on them:

| Knob | Control | What it does |
|---|---|---|
| 1 | Growl | Opens the mouth U > O > A and pushes the LAYER |
| 2 | Mangle | Pushes every module at once |
| 3 | Vowel | What the bass says |
| 4 | Cutoff | The filter |
| 5 | Layer FM | How hard the tearout layer growls |
| 6 | Grit 1 Drive | The first GRIT stage |
| 7 | Squash | The 3-band squash |
| 8 | Drop | The 808's pitch drop |

**Play it:** put TOXN on a MIDI track and select (or arm) the track. The S49's keys play it.

**Knobs, the quick way:** with the S49's Live integration set up (install Komplete Kontrol from Native Access and keep the S49's firmware up to date), press **PLUGIN** on the S49, pick TOXN with the buttons over the display, and turn the knobs. Page 1 is the eight above. Use the arrows for the rest.

**Knobs, your own way (MIDI Learn):** this works on any controller and is saved with your Live set.

1. Put the S49 in MIDI mode with a template whose knobs send MIDI CC.
2. In TOXN, right-click any knob, fader, switch, the TALK PAD or a power button, and choose **MIDI Learn**. The bar at the bottom says it's waiting.
3. Turn a knob on the S49. The bar says which CC took it over.
4. Right-click again for **Forget MIDI**, or **MIDI Learn again** to move it to another knob.

**Macros on the S49:** press **MACROS** in TOXN, right-click **MACRO 1** to **MACRO 4** and MIDI learn each to a knob. Four knobs then play a whole set of moves each.

**Mod wheel:** the S49's mod wheel plays the **WHEEL** row of TOXN's mod matrix (under MOVE). Every factory preset has it set up already.

The track TOXN is on has to get the S49's MIDI, so leave its **MIDI From** on **All Ins** or set it to the S49. In the standalone app, pick the S49 under **Options > Audio/MIDI Settings**.

Click the TOXN logo at the top left to see the version and these controller tips. Click anywhere or press Esc to close it.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `TOXN.vst3` from `/Library/Audio/Plug-Ins/VST3`, `TOXN.component` from `/Library/Audio/Plug-Ins/Components`, and `TOXN.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > TOXN > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing TOXN would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. TOXN's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
