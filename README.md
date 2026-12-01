# Snag

A free VST3 plugin for FL Studio. Paste a YouTube link (or drop an audio file on it) and Snag grabs the audio, finds the BPM and key, and lets you drag the sample straight into your project.

![Snag](installer/art/screenshot.png)

## Install

1. Download `snag-installer-v1.0.0.exe` from [Releases](../../releases).
2. Close FL Studio and run the installer. Windows may say "Windows protected your PC" because the installer isn't signed: click **More info → Run anyway**.
3. In FL Studio: **Options → Manage plugins → Find installed plugins**, then add **Snag** to any mixer track.

Running the installer again lets you **Repair** or **Uninstall**. You can also uninstall from Windows Settings → Apps, or Start menu → Snag → Uninstall Snag.

## Use

- Paste a YouTube link into the box. It starts on its own, no Enter needed.
- Pick **WAV** or **MP3**.
- Or drag any WAV, MP3, FLAC, OGG or AIFF file onto the plugin to get its BPM and key.
- Drag the **DRAG INTO FL STUDIO** button onto a channel or the playlist.
- Samples are saved to `Documents\Image-Line\FL Studio\Audio\Snag` (the folder button opens it).

## Build from source

Needs Windows, Visual Studio 2022 (C++ workload), CMake 3.22+, Node.js 18+, and a static `ffmpeg.exe` on PATH.

```powershell
cmake -B build
cmake --build build --config Release --target Snag_VST3 snag_test
build\snag_test_artefacts\Release\snag_test.exe
```

JUCE 8.0.12 is downloaded automatically, or put a JUCE checkout in `JUCE/`.

To build the installer (needs [Inno Setup 6](https://jrsoftware.org/isinfo.php)): `.\installer\build.ps1`. It installs the engine's npm packages, downloads `yt-dlp.exe`, copies `node.exe` and `ffmpeg.exe` from your PATH, and writes `installer\Output\snag-installer-v<version>.exe`.

## How it works

- **Download:** [yt-dlp](https://github.com/yt-dlp/yt-dlp) + [FFmpeg](https://ffmpeg.org). Snag keeps its own copy of yt-dlp in `%APPDATA%\Snag` and updates it weekly, since YouTube changes break old versions.
- **BPM and key:** [Essentia.js](https://github.com/MTG/essentia.js) running in Node (`engine/analyze.js`). If that fails, a built-in fallback analyser in `source/analysis.h` is used.
- **Plugin:** [JUCE](https://juce.com), all in `source/plugin.cpp`.

## License

AGPL-3.0, because Snag uses Essentia.js. See `installer/THIRD-PARTY.txt` for the bundled tools.

Only download audio you have the right to use.
