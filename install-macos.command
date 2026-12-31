#!/usr/bin/env bash
# TapeDeck one-click installer for macOS — double-click this file.
# It copies the plugin to the right folders and removes the quarantine flag.
cd "$(dirname "$0")"
./install.sh
echo ""
echo "Done. Press any key to close this window..."
read -n 1 -s
