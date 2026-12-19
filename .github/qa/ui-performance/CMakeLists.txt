cmake_minimum_required(VERSION 3.20)
project(UiPerformancePreflight LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(HostProbe HostProbe.cpp)
target_link_libraries(HostProbe PRIVATE d3d11 dxgi dwmapi mincore user32)

enable_testing()
add_executable(HostCheckTests HostCheckTests.cpp)
add_test(NAME host_admission COMMAND HostCheckTests)
