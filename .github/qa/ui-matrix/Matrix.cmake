# Only included explicitly in the isolated UI evidence build; never package this target.
if(NOT WIN32 OR NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  message(FATAL_ERROR "The matrix uses the standalone native Windows project")
endif()
function(gsw_attach_ui_matrix)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
  # Delegate ordinary smoke commands to their original entry point. The additional
  # driver does not change the implementation of any widget or existing test.
  set_source_files_properties(src/main.cpp PROPERTIES COMPILE_DEFINITIONS "main=workbenchSmokeMain")
  target_sources(GaussianSceneWorkbench PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Matrix.cpp")
  target_link_libraries(GaussianSceneWorkbench PRIVATE Qt6::Test)
  set_target_properties(GaussianSceneWorkbench PROPERTIES OUTPUT_NAME "GSW UI Matrix")
endfunction()
cmake_language(DEFER CALL gsw_attach_ui_matrix)
