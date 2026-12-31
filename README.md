# TapeDeck — VST3 / AU / LV2 tape-deck plugin (BETA)

> **This plugin is being developed for Weserbergland's fourth album
> (working title "Tallin").**
>
> **This is a BETA version. Test it at your own risk.** Back up your
> sessions before using it on anything important.

## ⬇️ Download & install (2 minutes, no terminal needed)

👉 **[Download TapeDeck v0.2.0-beta1](https://github.com/Ketilpetil/tapedeck-vst/releases/tag/v0.2.0-beta1)** — pick the zip for your OS (macOS or Linux).

**macOS** (most DAWs):
1. Download `TapeDeck-v0.2.0-beta1-macos.zip` and double-click it to unzip.
2. Double-click **`install-macos.command`** in the unzipped folder (macOS may ask
   permission the first time — click "OK"/"Allow").
3. Open your DAW and **rescan plugins**. Done — TapeDeck appears as an effect/instrument plugin.

**Linux**: download the linux zip, unzip, then run `./install.sh` from the unzipped
folder in a terminal (or copy `TapeDeck.vst3` to `~/.vst3/` and `TapeDeck.lv2` to `~/.lv2/`).
Then rescan plugins in your DAW.

No Windows build yet. macOS builds are **signed & notarized** when the
maintainer has an Apple Developer ID configured (removes the Gatekeeper
warning). If you get a "cannot be opened" warning anyway, the included
installer script already removes the quarantine flag — otherwise right-click
the `.vst3` → "Open" once, or run `xattr -cr ~/Library/Audio/Plug-Ins/VST3/TapeDeck.vst3`.

![TapeDeck v0.2.0-beta1 — 4 decks, routing matrix, Neve preamps, master comp + mixer](docs/screenshot.jpg)

TapeDeck is a 4-track tape-looper/saturator plugin. The tape engine is the
**same DSP code as the tape deck in the Transformator DAW**, so it behaves
exactly like the hardware-inspired decks there: varispeed pitch (speed
changes pitch, seamlessly), wow/flutter, worn tape, "tape eat" dropouts,
REC-time tape saturation, reverse, and LIVE looping that follows the host's
loop region.

## What it does

- **4 tape decks**, each with: tape length, REC, erase, LIVE (follows host
  loop), REV (reverse), varispeed **speed** (pitch follows speed),
  flutter, worn, tape-eat, saturation.
- **Internal routing matrix** (always visible in the editor): route the
  plugin input and any deck output into any deck's REC or to the plugin
  output. Deck-to-deck goes through a one-block delay, so feedback loops are
  safe.
- **Neve 1073/1081 channel strip per deck** (mic gain, HPF, 3-band EQ, silk,
  transformer drive, output gain, 33609-style optical compressor). With all
  Neve parameters at zero the channel is bypassed, giving a clean signal
  path; turn up DRIVE / mic gain for the extreme transformer distortion.
- **Deck OUT faders** (post-Neve, pre-matrix) + **master compressor**
  (threshold/ratio/knee) and **brickwall limiter** (threshold/release/
  lookahead/true-peak) on the master bus, with an OUT level meter and a GR
  (gain reduction) meter.
- **MIDI pitch mode** per deck: `speed = 2^((note - root) / 12)` with
  `root` defaulting to C1 (MIDI 24) — no pitch detection, so if the tape
  really plays C1 you always hear exactly the note you send. Monophonic
  (last note latches); with **POLY** on, up to 4 held notes are spread
  across the 4 decks. In MIDI mode the note overrides the speed knob.
- **Every parameter is automatable from your DAW** (VST3 parameter
  automation), including REC, REV, LIVE, mode, speed (varispeed) and all
  matrix cells. Full state save/restore.

## Install

Yes — basically you just drag it to the right folder, then rescan plugins in
your DAW:

- **macOS**: copy `TapeDeck.vst3` to `~/Library/Audio/Plug-Ins/VST3/`
  (if your DAW only scans `~/Library/Audio/Plug-Ins/VST/`, put it there
  too). The AU goes to
  `~/Library/Audio/Plug-Ins/Components/`. If macOS complains, run
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/TapeDeck.vst3`.
- **Linux (Ubuntu/Debian)**: copy `TapeDeck.vst3` to `~/.vst3/` and
  `TapeDeck.lv2` to `~/.lv2/` (or run `./install.sh` from the unzipped
  download). Then rescan in Ardour / Bitwig / Carla / REAPER.

Prebuilt binaries are attached to the releases (macOS + Linux). Windows is
not built for now.

## Build from source

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target TapeDeckVST_All -j
```

Formats built per platform: **macOS**: VST3 + AU + Standalone app.
**Linux**: VST3 + LV2 + Standalone. Requires JUCE 8 (fetched automatically,
or a local checkout at `../JUCE`). CI builds releases automatically on tags
(`v*`).

## License & credits

**Short version: free to use, modify and share — source code included.**
Your music and DAW sessions are yours; the GPL covers the plugin *code*, not
your audio output.

| Component | License | Notes |
|---|---|---|
| TapeDeck plugin code (this repository) | **GPL v3** — see [LICENSE](LICENSE) | Free to use/share/modify. If you distribute a modified build, you must share its source (this repo already does). |
| **JUCE** framework (fetched automatically at build time) | **GPL v3** — © JUCE Ltd | No fee for open-source use. A paid commercial JUCE license is only needed for closed-source distribution. Full text: https://www.gnu.org/licenses/gpl-3.0.html |
| Everything else (tape engine, Neve 1073/1081 emulation, compressor, limiter, GUI) | Original code, GPL v3 | From the Transformator DAW project — no other third-party code is used. |

See also [NOTICE.md](NOTICE.md). **Vibe-coded by Ketil Vestrum Einarsen with
Mistral Large ("le chonk").**
