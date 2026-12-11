cmake_minimum_required(VERSION 3.24)
project(SourceCropFileAcceptance LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Core)
get_filename_component(NATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../../../native" ABSOLUTE)
include("${NATIVE}/LasCodec.cmake")
add_executable(source_crop_files cli.cpp
  "${NATIVE}/src/LasPointIO.cpp" "${NATIVE}/src/SourceCloudCrop.cpp" "${NATIVE}/src/SourceCropPartition.cpp"
  "${NATIVE}/src/SourceCropPly.cpp" "${NATIVE}/src/SourceCropProcess.cpp")
target_include_directories(source_crop_files PRIVATE "${NATIVE}/src")
target_link_libraries(source_crop_files PRIVATE Qt6::Core gsw_laszip)
if(MSVC)
  target_compile_options(source_crop_files PRIVATE /utf-8 /Zc:__cplusplus /permissive-)
endif()
