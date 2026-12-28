#!/usr/bin/env bash
# Replay on the trusted Linux Ninja layout used by RC96. No application rebuild.
# Arguments: source root, existing native build, SDK usr, libE57Format.a, oracle site.
set -euo pipefail
test "$#" -eq 5
s=$(realpath "$1")
b=$(realpath "$2")
sdk=$(realpath "$3")
codec=$(realpath "$4")
site=$(realpath "$5")
n="$s/native"
o="$b/CMakeFiles/GaussianSceneWorkbench.dir/src"
g="$b/GaussianSceneWorkbench_autogen/UVLADIE3JM"
qt="$sdk/include/x86_64-linux-gnu/qt6"
lib="$sdk/lib/x86_64-linux-gnu"
bin="$b/Gaussian Scene Workbench"
p=$(realpath "${BASH_SOURCE[0]%.sh}.cpp")
p=${p%.cpp}
test -f "$p.py"
test -x "$bin"
test -f "$s/.github/qa/las-points/check_exchange.py"
test -f "$g/moc_WorkspaceDocument.cpp"
work=$(mktemp -d "${TMPDIR:-/tmp}/gsw-rc101.XXXXXXXX")
cd "$work"
mkdir home tmp
export HOME="$work/home" TMPDIR="$work/tmp" TMP="$work/tmp" TEMP="$work/tmp"
export LD_LIBRARY_PATH="$lib" PYTHONDONTWRITEBYTECODE=1
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 RAYON_NUM_THREADS=1
unset DISPLAY WAYLAND_DISPLAY GSW_LAS_QA_SITE
flags=(-std=c++20 -O0 -fPIC -DNDEBUG -DQT_GUI_LIB -DQT_CORE_LIB -I"$n/src" -I"$qt" -I"$qt"/Qt{Core,Gui,Widgets,OpenGL,Concurrent,Network,OpenGLWidgets} -I"$sdk"/include -I"$n"/third_party/{miniz,spz/src/cc,sibr-fps-counter})
c++ "${flags[@]}" -c "$g/moc_WorkspaceDocument.cpp" -o moc.o
c++ "${flags[@]}" -c "$p.cpp" -o test.o
objs=("$o"/{ModelExport,WorkspaceDocument,RecoveryStore,UntitledWorkspaceStorage,SceneEditModel,PlyPointCloudLoader,PointCloudCache,MeshCache,SceneCoordinates,ModelInteraction,CameraTrajectory,CameraDatasetInfo,LasModelExport,GaussianGlb,SpzIO}.cpp.o)
c++ test.o moc.o "${objs[@]}" "$b"/CMakeFiles/gsw_native_language_resources.dir/.qt/rcc/qrc_workbench_languages.cpp.o -Wl,--start-group "$b"/libgsw_{runtime_components,resource_budget,native_installation,project_package,project_zip,quality_mip_contract,las_points,laszip,spz,e57,text_points}.a "$codec" -Wl,--end-group -L"$lib" -lQt6Gui -lQt6Core -lQt6Concurrent -lQt6Network -lxerces-c -lz -lzstd -pthread -o survey
sha256sum "$bin" survey >&2
PYTHONPATH="$site" python3 -B "$p.py" "$work/survey" "$bin" "$s/.github/qa/las-points"
