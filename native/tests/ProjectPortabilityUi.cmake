# Opt-in source replacement in a separate local test build only.
# Pass this file to CMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE.
function(gsw_project_portability_probe)
  get_target_property(app_sources GaussianSceneWorkbench SOURCES)
  list(LENGTH app_sources before)
  list(FILTER app_sources EXCLUDE REGEX "(^|/)src/main[.]cpp$")
  list(LENGTH app_sources after)
  math(EXPR expected "${after} + 1")
  if(NOT before EQUAL expected)
    message(FATAL_ERROR "Expected exactly one Workbench main.cpp")
  endif()
  list(APPEND app_sources "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ProjectPortabilityUiTests.cpp")
  set_target_properties(GaussianSceneWorkbench PROPERTIES
    SOURCES "${app_sources}"
    OUTPUT_NAME "gsw_project_portability_probe")
endfunction()
cmake_language(DEFER CALL gsw_project_portability_probe)
