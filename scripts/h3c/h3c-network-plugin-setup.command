#!/bin/bash
# H3C fork only, not for upstream: put the Studio-tagged Open Bamboo network plug-in that ships
# beside this script into the folder OrcaSlicer loads it from. An H3C raises HMS 0500-0500-0001-0031
# for app certificates installed without Bambu Studio's c_type/c_capability tag, which upstream
# Open Bamboo leaves out. The first time a file is replaced, the old one is kept as
# <name>.bak-before-h3c-installer.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
dst="$HOME/Library/Application Support/OrcaSlicer/plugins"

finish() { echo; read -n1 -r -s -p "Press any key to close this window."; echo; exit "$1"; }

if pgrep -xq OrcaSlicer; then
    echo "OrcaSlicer is running. Quit it, then run this again."
    finish 1
fi

mkdir -p "$dst" || finish 1
found=0
for src in "$here"/libbambu_networking_*.dylib; do
    [ -f "$src" ] || continue
    found=1
    name="$(basename "$src")"
    if [ -f "$dst/$name" ]; then
        if cmp -s "$src" "$dst/$name"; then
            echo "$name is already installed."
            continue
        fi
        if [ ! -f "$dst/$name.bak-before-h3c-installer" ]; then
            cp -p "$dst/$name" "$dst/$name.bak-before-h3c-installer" || finish 1
            echo "Kept the old $name as $name.bak-before-h3c-installer"
        fi
    fi
    cp "$src" "$dst/$name" || finish 1
    xattr -d com.apple.quarantine "$dst/$name" 2>/dev/null
    codesign --force -s - "$dst/$name" >/dev/null 2>&1
    echo "Installed $name into $dst"
done

if [ "$found" -eq 0 ]; then
    echo "No plug-in was found beside this script."
    finish 1
fi
echo "Done. Open OrcaSlicer to use it."
finish 0
