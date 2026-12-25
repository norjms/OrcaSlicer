#!/bin/bash
# H3C fork only: package an already built OrcaSlicer.app into a dmg that also carries
# the Studio-tagged Open Bamboo network plug-in and the script that installs it.
# Usage: scripts/h3c/package_mac_dmg.sh <arch> <folder with libbambu_networking_*.dylib> <output.dmg>
# With ORCA_SIGN_IDENTITY set, the app in the dmg is signed by sign_mac_app.sh. The signature shows the certificate's
# name, and with it the account's email address, so sign the dmg for your own Macs and not the one on a public release.
set -euo pipefail
arch="${1:?arch, e.g. arm64}"
plugin_dir="${2:?folder with the Studio-tagged libbambu_networking_*.dylib}"
out="${3:?output dmg path}"
cd "$(dirname "$0")/../.."
source scripts/retry.sh
source scripts/create_dmg.sh

shopt -s nullglob
plugins=("$plugin_dir"/libbambu_networking_*.dylib)
if [ ${#plugins[@]} -eq 0 ]; then echo "no libbambu_networking_*.dylib in $plugin_dir" >&2; exit 1; fi

dmg_dir="build/$arch/OrcaSlicer_dmg"
rm -rf "$dmg_dir"
mkdir -p "$dmg_dir/H3C network plug-in"
cp -R "build/$arch/OrcaSlicer/OrcaSlicer.app" "$dmg_dir/"
if [ -n "${ORCA_SIGN_IDENTITY:-}" ]; then scripts/h3c/sign_mac_app.sh "$dmg_dir/OrcaSlicer.app"; fi
ln -sfn /Applications "$dmg_dir/Applications"
cp "${plugins[@]}" "$dmg_dir/H3C network plug-in/"
cp scripts/h3c/h3c-network-plugin-setup.command "$dmg_dir/H3C network plug-in/Install H3C network plug-in.command"
chmod +x "$dmg_dir/H3C network plug-in/Install H3C network plug-in.command"
rm -f "$out"
create_dmg "OrcaSlicer H3C" "$dmg_dir" "$out"
shasum -a 256 "$out"
