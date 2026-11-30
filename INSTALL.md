# Installing GRWL

GRWL is an 808 sound design synth by McEastland Media Group, with a tearout engine for growls, talking wobbles and screeches. It's an instrument you play from MIDI. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of GRWL isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **GRWL-0.1.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about GRWL-0.1.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **GRWL app:** runs on its own, in Applications

## Windows (10 or 11, 64-bit)

1. Double-click **GRWL-0.1.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. GRWL is in the Browser under **Plug-Ins > VST3 > McEastland Media Group**. Drag it onto an empty MIDI track, or onto a MIDI track's device area. It's an instrument, so it goes where a synth would.

In Logic or GarageBand, GRWL is under **Instruments > AU Instruments > McEastland Media Group**.

## Your first 808 in Ableton

1. Draw a MIDI clip on GRWL's track and add some low notes, around C1 to C2.
2. Press play. You hear a clean 808. Pick a preset from the bank (the 808 ones are clean, the TEAROUT ones are mangled), or turn **MANGLE** up.
3. In MONO, overlap two notes in the clip and the 808 glides between them.
4. Press **PRINT** to bounce the sound into a new layer, switch on **PLAY PRINT**, and the modules mangle the print again.

Pick your **COLOR** at the bottom right and your analyzer at the top right of the display. Click **KEYS** at the bottom left for an on-screen keyboard to try sounds with the mouse. All of these are saved with your set.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `GRWL.vst3` from `/Library/Audio/Plug-Ins/VST3`, `GRWL.component` from `/Library/Audio/Plug-Ins/Components`, and `GRWL.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > GRWL > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing GRWL would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. GRWL's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
