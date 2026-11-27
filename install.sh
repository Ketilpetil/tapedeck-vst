#!/usr/bin/env bash
# TapeDeck plugin installer — copies the bundles to the standard per-user
# plugin folders for your OS. Run from the unzipped download folder:
#   ./install.sh
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"

case "$(uname -s)" in
  Darwin)
    mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components" "$HOME/Library/Audio/Plug-Ins/VST"
    if [ -d "$DIR/TapeDeck.vst3" ]; then
      cp -R "$DIR/TapeDeck.vst3" "$HOME/Library/Audio/Plug-Ins/VST3/"
      cp -R "$DIR/TapeDeck.vst3" "$HOME/Library/Audio/Plug-Ins/VST/" 2>/dev/null || true
      xattr -cr "$HOME/Library/Audio/Plug-Ins/VST3/TapeDeck.vst3" 2>/dev/null || true
      xattr -cr "$HOME/Library/Audio/Plug-Ins/VST/TapeDeck.vst3" 2>/dev/null || true
    fi
    if [ -d "$DIR/TapeDeck.component" ]; then
      cp -R "$DIR/TapeDeck.component" "$HOME/Library/Audio/Plug-Ins/Components/"
      xattr -cr "$HOME/Library/Audio/Plug-Ins/Components/TapeDeck.component" 2>/dev/null || true
    fi
    echo "Installed: TapeDeck.vst3 -> ~/Library/Audio/Plug-Ins/VST3 (and .../VST), AU -> ~/Library/Audio/Plug-Ins/Components"
    echo "Rescan plugins in your DAW."
    ;;
  Linux)
    mkdir -p "$HOME/.vst3" "$HOME/.lv2"
    [ -d "$DIR/TapeDeck.vst3" ] && cp -R "$DIR/TapeDeck.vst3" "$HOME/.vst3/"
    [ -d "$DIR/TapeDeck.lv2" ] && cp -R "$DIR/TapeDeck.lv2" "$HOME/.lv2/"
    echo "Installed: TapeDeck.vst3 -> ~/.vst3, TapeDeck.lv2 -> ~/.lv2"
    echo "Rescan plugins in your DAW (Ardour / Bitwig / Carla / REAPER)."
    ;;
  *)
    echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac
