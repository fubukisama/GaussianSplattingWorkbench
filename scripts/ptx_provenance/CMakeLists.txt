# Standalone, opt-in tool. No application, installer or project format changes.
cmake_minimum_required(VERSION 3.24)
project(GswPtxStructure LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(GSW_NATIVE "${CMAKE_CURRENT_LIST_DIR}/../../native" CACHE PATH "Workbench native directory")

add_library(ptx_reader STATIC "${GSW_NATIVE}/src/PtxImport.cpp")
target_include_directories(ptx_reader PUBLIC "${GSW_NATIVE}/src")
if(QT_HEADERS AND QT_CORE)
  # Optional matching isolated Qt SDK.
  target_include_directories(ptx_reader PUBLIC "${QT_HEADERS}" "${QT_HEADERS}/QtCore")
  target_link_libraries(ptx_reader PUBLIC "${QT_CORE}")
else()
  find_package(Qt6 REQUIRED COMPONENTS Core)
  target_link_libraries(ptx_reader PUBLIC Qt6::Core)
endif()
add_executable(gsw-ptx-structure main.cpp)
target_link_libraries(gsw-ptx-structure PRIVATE ptx_reader)

option(GSW_PTX_TESTS "Build native reader controls and synthetic receipt tests" OFF)
if(GSW_PTX_TESTS)
  enable_testing()
  find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
  add_executable(ptx_control "${GSW_NATIVE}/tests/PtxImportTests.cpp")
  target_link_libraries(ptx_control PRIVATE ptx_reader)
  add_test(NAME original_ptx_import COMMAND ptx_control)
  add_executable(ptx_fixture fixture.cpp)
  target_link_libraries(ptx_fixture PRIVATE ptx_reader)
  add_test(NAME ptx_structure_cli COMMAND "${Python3_EXECUTABLE}" -I -B
    "${CMAKE_CURRENT_LIST_DIR}/verify.py" --exe $<TARGET_FILE:gsw-ptx-structure>
    --fixture $<TARGET_FILE:ptx_fixture>)
endif()

# Separate opt-in dependency. Never change the native application or the
# station-only executable when this option is disabled.
option(GSW_PTX_CROP "Enable new Linux crop bundles and deterministic replay" OFF)
if(GSW_PTX_CROP)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Crop bundle publication currently requires Linux RENAME_NOREPLACE")
  endif()
  set(N "${GSW_NATIVE}/src")
  include("${GSW_NATIVE}/LasCodec.cmake")
  add_library(structure_crop STATIC "${N}/SourceCloudCrop.cpp" "${N}/SourceCropPartition.cpp"
    "${N}/SourceCropPly.cpp" "${N}/ScenePointEdits.cpp" "${N}/LasPointIO.cpp")
  target_link_libraries(structure_crop PUBLIC ptx_reader gsw_laszip)
  target_sources(gsw-ptx-structure PRIVATE crop.cpp)
  target_compile_definitions(gsw-ptx-structure PRIVATE GSW_PTX_CROP=1)
  target_link_libraries(gsw-ptx-structure PRIVATE structure_crop)
  if(GSW_PTX_TESTS)
    add_executable(crop_control control.cpp "${N}/SourceCropProcess.cpp")
    target_link_libraries(crop_control PRIVATE structure_crop)
    add_test(NAME ptx_crop_bridge COMMAND "${Python3_EXECUTABLE}" -I -B
      "${CMAKE_CURRENT_LIST_DIR}/test_crop.py" --exe $<TARGET_FILE:gsw-ptx-structure>
      --fixture $<TARGET_FILE:ptx_fixture> --control $<TARGET_FILE:crop_control>)
  endif()
endif()
