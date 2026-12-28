#!/bin/sh
# Installs LNtune for the current user. Run "./install.sh remove" to uninstall.
set -eu
cd "$(dirname "$0")"
bin="$HOME/.local/bin"
rm -rf "$HOME/.vst3/LNtune.vst3" "$HOME/.lv2/LNtune.lv2" "$HOME/.clap/LNtune.clap" "$bin/LNtune"
if [ "${1:-}" = remove ]; then echo "LNtune removed."; exit 0; fi
mkdir -p "$HOME/.vst3" "$HOME/.lv2" "$HOME/.clap" "$bin"
cp -R LNtune.vst3 "$HOME/.vst3/"
cp -R LNtune.lv2 "$HOME/.lv2/"
cp LNtune.clap "$HOME/.clap/"
cp LNtune "$bin/"
echo "LNtune installed. Rescan plugins in your DAW, or run $bin/LNtune."
