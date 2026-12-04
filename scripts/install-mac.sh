#!/bin/bash
# Installs the AU and VST3 for the current user. Run from the folder that holds the plug-ins:
#   bash install-mac.sh
set -euo pipefail
cd "$(dirname "$0")"

AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$AU_DIR" "$VST3_DIR"

rm -rf "$AU_DIR/RandyGoat Ring Mod.component" "$VST3_DIR/RandyGoat Ring Mod.vst3"
cp -R "RandyGoat Ring Mod.component" "$AU_DIR/"
cp -R "RandyGoat Ring Mod.vst3" "$VST3_DIR/"

# Downloaded files are quarantined by macOS; these builds are ad-hoc signed, not notarised.
xattr -dr com.apple.quarantine "$AU_DIR/RandyGoat Ring Mod.component" "$VST3_DIR/RandyGoat Ring Mod.vst3" 2>/dev/null || true

# Make Logic / GarageBand rescan Audio Units.
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "Installed:"
echo "  $AU_DIR/RandyGoat Ring Mod.component"
echo "  $VST3_DIR/RandyGoat Ring Mod.vst3"
