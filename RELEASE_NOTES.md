TapeDeck v0.2.0-beta1 — BETA

Beta for a small circle of testers (macOS). Same warning as alpha: test at
your own risk, back up sessions.

Changes since v0.1.0-alpha1:
- Loop START/STOP points per deck as knobs on the loop waveform; the two
  points cannot cross each other (REV covers reverse). Playhead/transport
  line only travels between start and stop.
- Moving start/stop no longer produces a tape-scrub sound — the playhead
  stays put and only the loop boundaries move (click-free, ~6 ms crossfade
  at the loop wrap).
- Mixer strip below the decks: per-deck phase-invert button, PAN knob,
  horizontal VOL fader (post-matrix) and a stereo L/R meter showing the
  post-mixer level with peak hold.
- ERASE now clears the waveform display immediately (fresh REC draws a new
  waveform instead of the previous one).
- PLAY/STOP transport button per deck; second REC starts the loop at once
  (overdub) instead of waiting.
- Various click/scratch fixes (loop-point crossfade, eat smoothing).

macOS: VST3 + AU. Linux: VST3 + LV2. No Windows build yet. Unsigned builds —
expect a Gatekeeper warning on macOS. GPL v3, built with JUCE.

TapeDeck v0.1.0-alpha1 — ALPHA

Tape-deck plugin under development for Weserbergland's fourth album (working
title "Tallin"). Test at your own risk.

- 4 tape decks (same DSP as the Transformator DAW tape deck): REC/loop,
  varispeed pitch, flutter, worn tape, tape-eat, REC saturation, reverse,
  LIVE loop following the host loop region.
- Always-visible internal routing matrix (plugin in + 4 decks -> 4 RECs +
  out), deck-to-deck with one-block delay (feedback-safe).
- Neve 1073/1081 channel strip per deck (clean/bypassed at zero settings,
  extreme transformer drive available), deck OUT faders.
- Master compressor + brickwall limiter, OUT meter + GR meter.
- MIDI pitch mode per deck (speed = 2^((note-root)/12), root default C1,
  last-note latch, POLY spreads up to 4 notes over the decks).
- All parameters automatable from the host (VST3); state save/restore.

macOS: VST3 + AU. Linux: VST3 + LV2. No Windows build yet.
Install by copying to the plugin folder for your OS/DAW (see README), then
rescan. GPL v3, built with JUCE. Vibe-coded by Ketil Vestrum Einarsen with
Mistral Large ("le chonk").
