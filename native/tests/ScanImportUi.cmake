# Standalone test build only. Pass via CMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE.
function(gsw_scan_import_probe)
  get_target_property(sources GaussianSceneWorkbench SOURCES)
  list(LENGTH sources before)
  list(FILTER sources EXCLUDE REGEX "(^|/)src/main[.]cpp$")
  list(LENGTH sources after)
  math(EXPR expected "${after} + 1")
  if(NOT before EQUAL expected)
    message(FATAL_ERROR "Expected exactly one Workbench main.cpp")
  endif()
  list(APPEND sources "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ScanImportUiTests.cpp")
  set_target_properties(GaussianSceneWorkbench PROPERTIES SOURCES "${sources}" OUTPUT_NAME gsw_scan_import_probe)
  target_link_libraries(GaussianSceneWorkbench PRIVATE E57Format)
  if(GSW_SCAN_CANCEL_QA)
    # Test build only. Route the two window call sites through observers.
    # Both workers and the installed application's build remain unchanged.
    set_property(SOURCE src/ModelImportDialog.cpp APPEND PROPERTY
                 COMPILE_DEFINITIONS readCyclone=observeCyclone)
    set_property(SOURCE src/E57Window.cpp APPEND PROPERTY
                 COMPILE_DEFINITIONS readE57Stations=observeE57)
    set_property(SOURCE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ScanImportUiTests.cpp"
                 APPEND PROPERTY COMPILE_DEFINITIONS GSW_SCAN_CANCEL_QA)
  endif()
endfunction()
cmake_language(DEFER CALL gsw_scan_import_probe)
