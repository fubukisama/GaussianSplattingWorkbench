# Linux CPU acceptance only. The product source tree is read-only.
cmake_minimum_required(VERSION 3.24)
project(PumpReturnsProbe LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(GSW_NATIVE "${CMAKE_CURRENT_LIST_DIR}/../../../native" CACHE PATH "RC130 native source")
set(N "${GSW_NATIVE}/src")
set(T "${GSW_NATIVE}/third_party")
foreach(item QT_HEADERS QT_MOC QT_CORE QT_GUI CODEC_HEADERS CODEC_BUILD XERCES_LIB)
  if(NOT EXISTS "${${item}}")
    message(FATAL_ERROR "Set ${item} to a verified dependency")
  endif()
endforeach()
include("${GSW_NATIVE}/LasCodec.cmake")
add_library(pump_import STATIC "${N}/E57Import.cpp")
target_include_directories(pump_import PUBLIC "${N}" "${CODEC_HEADERS}" "${CODEC_BUILD}"
  "${QT_HEADERS}" "${QT_HEADERS}/QtCore")
target_link_libraries(pump_import PUBLIC "${CODEC_BUILD}/libE57Format.a" "${XERCES_LIB}" "${QT_CORE}")
add_executable(pump_fields "${GSW_NATIVE}/tests/E57FieldTests.cpp")
target_link_libraries(pump_fields PRIVATE pump_import)
add_custom_command(OUTPUT moc_workspace.cpp COMMAND "${QT_MOC}"
  "-I${QT_HEADERS}" "-I${QT_HEADERS}/QtCore" "-I${QT_HEADERS}/QtGui"
  "${N}/WorkspaceDocument.h" -o moc_workspace.cpp DEPENDS "${N}/WorkspaceDocument.h" VERBATIM)
add_executable(pump_a pump_a.cpp moc_workspace.cpp
  "${N}/WorkspaceDocument.cpp" "${N}/ExternalBackupStore.cpp" "${N}/RecoveryStore.cpp"
  "${N}/PortableProject.cpp" "${N}/ScenePointEdits.cpp" "${N}/UntitledWorkspaceStorage.cpp"
  "${T}/miniz/miniz.c" "${N}/SourceCloudCrop.cpp" "${N}/SourceCropPartition.cpp"
  "${N}/SourceCropPly.cpp" "${N}/SourceCropProcess.cpp" "${N}/LasPointIO.cpp" "${N}/LasPointProcess.cpp")
target_include_directories(pump_a PRIVATE "${QT_HEADERS}/QtGui" "${T}/miniz")
target_link_libraries(pump_a PRIVATE pump_import gsw_laszip "${QT_GUI}")
enable_testing()
add_test(NAME e57_station_fields COMMAND pump_fields)
