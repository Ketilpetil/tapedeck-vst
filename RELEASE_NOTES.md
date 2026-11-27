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
