<p align="center">
  <img src="docs/banner.png" alt="Snag" width="100%">
</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/badge/download-latest-E2231A?style=for-the-badge&logo=windows&logoColor=white" alt="Download latest"></a>
  <img src="https://img.shields.io/badge/FL%20Studio-VST3-1A1A1A?style=for-the-badge" alt="FL Studio VST3">
  <img src="https://img.shields.io/badge/windows-10%20%7C%2011-1A1A1A?style=for-the-badge" alt="Windows 10 | 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-AGPL--3.0-1A1A1A?style=for-the-badge" alt="AGPL-3.0 license"></a>
</p>

<p align="center">
  <b>A free FL Studio plugin that turns a YouTube link into a sample with its BPM and key.</b><br>
  One installer. Everything it needs comes bundled.
</p>

<p align="center">
  <img src="docs/screenshot.png" alt="Snag in FL Studio" width="480">
</p>

## Features

- **Paste a link, get a sample.** Paste a YouTube link and Snag downloads the audio as WAV or MP3. No Enter needed, it starts on its own.
- **BPM and key.** Finds the tempo and key of every sample, with the Camelot number and relative key for mixing.
- **Drag it straight in.** Drag the **DRAG INTO FL STUDIO** button onto a channel or the playlist.
- **Works on your own files too.** Drop any WAV, MP3, FLAC, OGG or AIFF file on the plugin to get its BPM and key.
- **Nothing else to install.** yt-dlp, FFmpeg and Node come bundled, and yt-dlp updates itself weekly so YouTube changes don't break it.
- **Keeps your samples tidy.** Everything is saved to one folder, one click away.

## Download

Grab `snag-installer-v1.0.0.exe` from the [latest release](../../releases/latest), close FL Studio and run it.

Then in FL Studio go to **Options → Manage plugins → Find installed plugins**, and add **Snag** to any mixer track.

Updating? Just run the new installer. It deletes the old copy and installs the new one, and your samples are kept.

> [!NOTE]
> The installer isn't code-signed, so Windows may show **"Windows protected your PC"** the first time. Click **More info**, then **Run anyway**.

**Requirements:** Windows 10 or 11 (64-bit) and FL Studio 20 or later.

## How to use

1. Add **Snag** to a mixer track and open it.
2. Pick **WAV** or **MP3**.
3. Paste a YouTube link into the box. Snag downloads it and shows the BPM and key.
4. Drag the **DRAG INTO FL STUDIO** button onto a channel or the playlist.
5. Click the folder button to open your samples folder.

### Drop a file

<img src="docs/drop.png" alt="Dropping a file on Snag" width="300" align="right">

Drag any audio file from Explorer onto Snag to get its BPM and key without downloading anything.

- Works with WAV, MP3, FLAC, OGG and AIFF.
- The whole plugin lights up when you can drop.
- The file stays where it is. Snag only reads it.

<br clear="right">

## Where things go

| What | Where |
| --- | --- |
| The plugin | `C:\Program Files\Common Files\VST3\Snag.vst3` |
| Your samples | `Documents\Image-Line\FL Studio\Audio\Snag` |
| Snag's copy of yt-dlp | `%APPDATA%\Snag` |
| Uninstaller | `C:\Program Files\Snag` |

## FAQ

<details>
<summary><b>Why does a link fail to download?</b></summary>
<br>
Usually YouTube changed something. Snag updates yt-dlp once a week, so try again later. Private, age-restricted and members-only videos can't be downloaded.
</details>

<details>
<summary><b>How accurate is the BPM and key?</b></summary>
<br>
Very close on most beats and loops. Songs with tempo changes or no clear key can come out wrong, so trust your ears on those. The BPM sometimes lands on half or double the real tempo.
</details>

<details>
<summary><b>Does it work in other DAWs?</b></summary>
<br>
It's a normal VST3, so it loads in other DAWs, but dragging the sample in is only tested in FL Studio.
</details>

<details>
<summary><b>How do I uninstall it?</b></summary>
<br>
Windows Settings → Apps → Snag, or Start menu → Snag → Uninstall Snag. Running the installer again also lets you uninstall. Your samples are kept.
</details>

<details>
<summary><b>Why does Windows warn me when I run the installer?</b></summary>
<br>
The installer isn't code-signed, so SmartScreen doesn't know it yet. Click <b>More info</b>, then <b>Run anyway</b>. You can also build it yourself from the source below.
</details>

## Build from source

Needs Visual Studio 2022 (C++ workload), CMake 3.22+, Node.js 18+, and a static `ffmpeg.exe` on PATH. JUCE 8.0.12 downloads on its own.

```powershell
cmake -B build
cmake --build build --config Release --target Snag_VST3
```

To build the installer, install [Inno Setup 6](https://jrsoftware.org/isinfo.php) and run `installer\build.ps1`. It writes `installer\Output\snag-installer-v<version>.exe`.

<details>
<summary><b>What's in the repo</b></summary>
<br>

| File | What it holds |
| --- | --- |
| `source/plugin.cpp` | The plugin window, downloading and drag and drop |
| `source/analysis.h` | Finding the bundled tools, plus a fallback BPM and key detector |
| `source/test.cpp` | Self-test for the BPM and key detector |
| `source/snapshot.cpp` | Renders screenshots of the plugin without FL Studio |
| `engine/analyze.js` | BPM and key detection with Essentia.js |
| `installer/snag.iss` | The installer |
| `installer/build.ps1` | Bundles the tools and builds the installer |

</details>

## License

[AGPL-3.0](LICENSE), because Snag uses [Essentia.js](https://github.com/MTG/essentia.js). Bundled tools are listed in [THIRD-PARTY.txt](installer/THIRD-PARTY.txt).

<sub>Snag isn't affiliated with or endorsed by Image-Line or YouTube. Only download audio you have the right to use.</sub>
