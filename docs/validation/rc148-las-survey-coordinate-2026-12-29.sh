#!/usr/bin/env bash
# RC148 synthetic replay, Linux x86_64. Run from any directory with three explicit
# inputs: verified source root, Qt development usr prefix, matching gsw_laszip archive.
set -euo pipefail
umask 077
test "$#" -eq 3
N=$(realpath -e "$1/native")
SDK=$(realpath -e "$2")
ARCHIVE=$(realpath -e "$3")
BASE=$(realpath -e "${BASH_SOURCE[0]%.sh}.cpp")
BASE=${BASE%.cpp}
lib=/usr/lib/x86_64-linux-gnu
test -f "$BASE.py" && test -f "$ARCHIVE"
test -f "$N/src/LasPointIO.cpp"
OUT=$(mktemp -d "${TMPDIR:-/tmp}/gsw-rc148.XXXXXXXX")
printf 'New isolated build directory: %s\n' "$OUT" >&2
mkdir "$OUT/home" "$OUT/tmp"
export HOME="$OUT/home" TMPDIR="$OUT/tmp" LD_LIBRARY_PATH="$SDK/lib/x86_64-linux-gnu"
unset DISPLAY WAYLAND_DISPLAY
{
qt="$SDK/include/x86_64-linux-gnu/qt6"
las="$N/third_party/laszip"
flags=(-std=c++20 -O2 -DNDEBUG -fPIC -ffunction-sections -fdata-sections -I"$N/src" -I"$qt" -I"$qt/QtCore" -I"$qt/QtGui" -I"$las/dll" -I"$las/include/laszip")
objects=()
for unit in LasPointIO LasPointProcess SceneCoordinates ResourceBudget QualityMipModelContract PointCloudCache MeshCache PlyPointCloudLoader; do
  c++ "${flags[@]}" -c "$N/src/$unit.cpp" -o "$OUT/$unit.o"
  objects+=("$OUT/$unit.o")
  printf 'Built %s\n' "$unit"
done
c++ "${flags[@]}" "$BASE.cpp" "${objects[@]}" -Wl,--gc-sections "$ARCHIVE" "$lib/libQt6Gui.so.6" "$lib/libQt6Core.so.6" -pthread -o "$OUT/probe"
sha256sum "$ARCHIVE" "$OUT/probe" "$BASE.cpp" "$BASE.py"
} >&2
python3 -I -B "$BASE.py" "$OUT/probe"
