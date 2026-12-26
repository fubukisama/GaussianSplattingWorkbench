# Called after all add_test() / set_tests_properties() calls in this directory.
# Limit conversion to the desktop tests actually registered on Linux. The
# offscreen suite and tests that do not select a QPA plugin keep their policy.
set(GSW_TEST_LINUX_QPA_PLATFORM "xcb" CACHE STRING "Single Linux desktop QPA plugin for native CTest")
if(NOT GSW_TEST_LINUX_QPA_PLATFORM MATCHES "^[a-zA-Z0-9_-]+$" OR GSW_TEST_LINUX_QPA_PLATFORM STREQUAL "windows")
  message(FATAL_ERROR "GSW_TEST_LINUX_QPA_PLATFORM must name one Linux Qt platform plugin")
endif()

add_executable(gsw_linux_qt_probe "${CMAKE_CURRENT_LIST_DIR}/LinuxQtProbe.cpp")
target_link_libraries(gsw_linux_qt_probe PRIVATE Qt6::Gui)
set_target_properties(gsw_linux_qt_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

function(gsw_linux_qt_tests)
  get_property(registered DIRECTORY PROPERTY TESTS)
  foreach(name IN LISTS registered)
    get_property(env TEST "${name}" PROPERTY ENVIRONMENT)
    if(NOT "QT_QPA_PLATFORM=windows" IN_LIST env)
      continue()
    endif()

    # Allow the Linux Qt installation / runner to supply its own plugin paths.
    list(FILTER env EXCLUDE REGEX "^(QT_PLUGIN_PATH|QT_QPA_PLATFORM|QT_QPA_PLATFORM_PLUGIN_PATH)=")
    set(qpa "QT_QPA_PLATFORM=${GSW_TEST_LINUX_QPA_PLATFORM}")
    list(APPEND env "${qpa}")
    set(probe_env "${qpa}")
    set(mode widgets)
    foreach(entry IN LISTS env)
      if(entry MATCHES "^QT_OPENGL=(desktop|software)$")
        set(mode "${CMAKE_MATCH_1}")
        list(APPEND probe_env "${entry}")
      endif()
    endforeach()
    if(mode STREQUAL "software")
      list(APPEND env LIBGL_ALWAYS_SOFTWARE=1)
      list(APPEND probe_env LIBGL_ALWAYS_SOFTWARE=1)
    endif()

    # A skipped setup does not reliably prevent CTest from running its
    # dependents. Fail the prerequisite so unavailable tests are Not Run.
    set(probe "native_linux_qt_${mode}_prerequisite")
    if(NOT TEST "${probe}")
      add_test(NAME "${probe}" COMMAND gsw_linux_qt_probe "${mode}")
      set_tests_properties("${probe}" PROPERTIES ENVIRONMENT "${probe_env}"
        FIXTURES_SETUP "${probe}" TIMEOUT 15)
    endif()
    set_property(TEST "${name}" PROPERTY ENVIRONMENT "${env}")
    set_property(TEST "${name}" APPEND PROPERTY FIXTURES_REQUIRED "${probe}")
  endforeach()
endfunction()

gsw_linux_qt_tests()
