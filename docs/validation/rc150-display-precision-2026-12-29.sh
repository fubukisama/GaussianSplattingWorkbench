#!/usr/bin/env bash
# Existing verified RC148 source root, Qt6 SDK usr, and matching RC148 replay build.
# Builds only the report control. The end-user diagnostic needs none of these.
set -euo pipefail
umask 077
test "$#" -eq 3
N=$(realpath -e "$1/native")
SDK=$(realpath -e "$2")
OB=$(realpath -e "$3")
BASE=$(realpath -e "${BASH_SOURCE[0]%.sh}.cpp")
BASE=${BASE%.cpp}
lib=/usr/lib/x86_64-linux-gnu
qt="$SDK/include/x86_64-linux-gnu/qt6"
test -x "$OB/probe"
OUT=$(mktemp -d "${TMPDIR:-/tmp}/gsw-rc150.XXXXXXXX")
mkdir "$OUT/home" "$OUT/tmp"
export HOME="$OUT/home" TMPDIR="$OUT/tmp" LD_LIBRARY_PATH="$SDK/lib/x86_64-linux-gnu"
unset DISPLAY WAYLAND_DISPLAY
c++ -std=c++20 -O2 -DNDEBUG -fPIC -ffunction-sections -fdata-sections \
    -I"$N/src" -I"$qt" -I"$qt/QtCore" -I"$qt/QtGui" "$BASE.cpp" \
    "$OB"/{SceneCoordinates,ResourceBudget,QualityMipModelContract,PointCloudCache,MeshCache,PlyPointCloudLoader}.o \
    -Wl,--gc-sections "$lib/libQt6Gui.so.6" "$lib/libQt6Core.so.6" -pthread -o "$OUT/report-probe"
sha256sum "$OB/probe" "$OUT/report-probe" >&2
python3 -I -B "$BASE.py" "$OB/probe" "$OUT/report-probe"
