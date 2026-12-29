#!/usr/bin/env bash
# Linux x86_64. Six explicit, trusted local inputs. No fetching or installation.
# Optional seventh argument: reuse the same freshly built RC149 objects from this recipe.
set -euo pipefail
umask 077
[[ $# == 6 || $# == 7 ]]
BASE=$(realpath -e "${BASH_SOURCE[0]%.sh}.cpp")
BASE=${BASE%.cpp}
root=$(realpath -e "$1")
N="$root/native"
S=$(realpath -e "$2")
D=$(realpath -e "$3")
B=$(realpath -e "$4")
archive=$(realpath -e "$5")
legacy=$(realpath -e "$6")/rc148-las-survey-coordinate-2026-12-29
fixture="$root/scripts/e57_provenance/fixture.cpp"
check_file() { [[ $(sha256sum "$1" | cut -d' ' -f1) == "$2" ]]; }
check_file "$legacy.cpp" 8f1f8b574646899a0911391654d2e91b2e808d66d7dc8c994dde380fe46a8247
check_file "$legacy.py" b559e84fe404cca97561029bd6760e5956776d7298ea351a88ee73ecaac4907a
check_file "$fixture" 2d7c7cf47da3181d799bcbd1381dacc55eceaf02d8a7c5e14de3dc02c4b426f7
out=$(mktemp -d "${TMPDIR:-/tmp}/gsw-rc152.XXXXXXXX")
echo "Isolated build: $out" >&2
mkdir "$out/home" "$out/tmp" "$out/obj"
L="$S/lib/x86_64-linux-gnu"
lib=/usr/lib/x86_64-linux-gnu
Q="$S/include/x86_64-linux-gnu/qt6"
export HOME="$out/home" TMPDIR="$out/tmp" LD_LIBRARY_PATH="$L"
unset DISPLAY WAYLAND_DISPLAY
src="$N/src"
third="$N/third_party"
O="$out/obj"
objflags=(-std=c++20 -O1 -fPIC -DNDEBUG -fdata-sections -ffunction-sections -I"$src" -I"$Q" -I"$Q/QtCore" -I"$Q/QtGui" -I"$third/miniz" -I"$third/laszip/dll" -I"$third/laszip/include/laszip" -I"$D/include" -I"$B" -I"$third/spz/src/cc")
first=(moc_workspace WorkspaceDocument PortableProject ExternalBackupStore RecoveryStore UntitledWorkspaceStorage ScenePointEdits LasPointIO LasPointProcess SourceCloudCrop SourceCropPartition SourceCropProcess SourceCropPly E57Import PtxImport)
rest=(ModelInteraction ModelExport LasModelExport GaussianGlb SpzIO CameraTrajectory RuntimeComponentEnvironment load-spz splat-types SceneCoordinates ResourceBudget QualityMipModelContract PointCloudCache MeshCache PlyPointCloudLoader)
if [[ $# == 7 ]]; then
  O=$(realpath -e "$7")
else
  "$S/lib/qt6/libexec/moc" -I"$Q" -I"$Q/QtCore" -I"$Q/QtGui" "$src/WorkspaceDocument.h" -o "$O/moc_workspace.cpp"
  cc -O1 -DNDEBUG -fPIC -c "$third/miniz/miniz.c" -o "$O/miniz.o"
  for u in "${first[@]}"; do
    file="$src/$u.cpp"
    if [[ $u == moc_workspace ]]; then file="$O/moc_workspace.cpp"; fi
    c++ "${objflags[@]}" -c "$file" -o "$O/$u.o"
  done
  for u in "${rest[@]}"; do
    file="$src/$u.cpp"
    case "$u" in
      load-spz|splat-types) file="$third/spz/src/cc/$u.cc";;
    esac
    c++ -DGSW_NATIVE_LAS "${objflags[@]}" -c "$file" -o "$O/$u.o"
  done
fi
objects=("$O/miniz.o")
for u in "${first[@]}" "${rest[@]}"; do objects+=("$O/$u.o"); done
link_probe() {
  c++ -DGSW_NATIVE_LAS "${objflags[@]}" "$1" "${objects[@]}" "$archive" "$B/libE57Format.a" \
    "$L/libxerces-c.so" "$lib/libQt6Gui.so.6" "$lib/libQt6Core.so.6" -Wl,--gc-sections -lz -lzstd -pthread -o "$out/$2"
}
link_probe "$legacy.cpp" pack
link_probe "$fixture" stations
link_probe "$BASE.cpp" project
sha256sum "$out/pack" "$out/stations" "$out/project" "$archive" "$B/libE57Format.a" >&2
python3 -I -B "$BASE.py" "$out/pack" "$out/stations" "$out/project" "$legacy.py"
