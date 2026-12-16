#!/usr/bin/env bash
# Packs the Release build into ScratchNotes-<version>-x86_64.AppImage (AP11, issue #58).
#
#   packaging/linux/make-appimage.sh <build dir> <version> <output dir>
#
# Needs appimagetool on PATH or in $APPIMAGETOOL. ALSA, FreeType and fontconfig come from the system, as on
# every Linux desktop; JACK is loaded at run time if present. ONNX Runtime and the Verovio fonts are inside.
set -euo pipefail

build_dir=$(realpath "$1")
version=$2
output_dir=$(realpath -m "$3")
here=$(cd "$(dirname "$0")" && pwd)
repo_root=$(cd "$here/../.." && pwd)
program="$build_dir/src/ScratchNotes_artefacts/Release"
tool=${APPIMAGETOOL:-appimagetool}

if [[ ! -x "$program/Scratch Notes" ]]; then
    echo "No Release build in $program" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
appdir="$work/ScratchNotes.AppDir"
mkdir -p "$appdir/usr/lib/scratchnotes" "$appdir/usr/share/applications" \
    "$appdir/usr/share/icons/hicolor/512x512/apps"
# The program finds libonnxruntime.so.1 through its RPATH $ORIGIN and verovio-data next to itself.
cp -a "$program/." "$appdir/usr/lib/scratchnotes/"
cp "$here/AppRun" "$appdir/AppRun"
cp "$here/scratchnotes.desktop" "$appdir/scratchnotes.desktop"
cp "$here/scratchnotes.desktop" "$appdir/usr/share/applications/"
cp "$repo_root/resources/Icon/ScratchNotes.png" "$appdir/scratchnotes.png"
cp "$repo_root/resources/Icon/ScratchNotes.png" "$appdir/usr/share/icons/hicolor/512x512/apps/scratchnotes.png"
ln -s scratchnotes.png "$appdir/.DirIcon"
cp "$repo_root/LICENSE" "$appdir/usr/lib/scratchnotes/LICENSE.txt"

mkdir -p "$output_dir"
target="$output_dir/ScratchNotes-$version-x86_64.AppImage"
ARCH=x86_64 "$tool" --no-appstream "$appdir" "$target"
echo "$target"
