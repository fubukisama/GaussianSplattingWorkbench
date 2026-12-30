#!/usr/bin/env bash
# Linux x86_64. Five explicit, trusted local inputs. No fetching or installation.
# Optional sixth argument: reuse the same RC152 objects from this recipe (identical native tree).
set -euo pipefail
umask 077
[[ $# == 5 || $# == 6 ]]
BASE=$(realpath -e "${BASH_SOURCE[0]%.sh}.cpp")
BASE=${BASE%.cpp}
root=$(realpath -e "$1")
N="$root/native"
S=$(realpath -e "$2")
D=$(realpath -e "$3")
B=$(realpath -e "$4")
archive=$(realpath -e "$5")
check_file() { [[ $(sha256sum "$1" | cut -d' ' -f1) == "$2" ]]; }
check_file "$N/src/GaussianPlyTransform.h" 1202c8f70735a99ae2b78dc41b19db474dfc2fed7958157145e9f34acd7c7cdf
check_file "$N/src/PlyPointCloudLoader.cpp" c86c03751b9762c5bce7035e5588a73f24c4ad5cff844213666dfeade1d17ebe
check_file "$N/src/ModelExport.cpp" 90b73adba184c02bc0300024eebbc5a5ef49de533513af8973995ed1636bc160
check_file "$N/src/WorkspaceDocument.cpp" 86224636cf787637e60be1056eda7e0276dba70a0f8c82f17cd02063101e24a2
out=$(mktemp -d "${TMPDIR:-/tmp}/gsw-rc154.XXXXXXXX")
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
if [[ $# == 6 ]]; then
  O=$(realpath -e "$6")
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
c++ -DGSW_NATIVE_LAS "${objflags[@]}" "$BASE.cpp" "${objects[@]}" "$archive" "$B/libE57Format.a" \
  "$L/libxerces-c.so" "$lib/libQt6Gui.so.6" "$lib/libQt6Core.so.6" -Wl,--gc-sections -lz -lzstd -pthread -o "$out/probe"
sha256sum "$out/probe" "$archive" "$B/libE57Format.a" >&2
python3 -I -B "$BASE.py" "$out/probe"
