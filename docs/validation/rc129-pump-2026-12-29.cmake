# RC129. Pump data © 2008 Carnahan-Proctor and Cross, Inc. No data included.
# Configure only in a new QA build via CMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE.
function(gsw_add_pump_check)
  add_executable(gsw_pump_check "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/rc129-pump-2026-12-29.cpp"
    src/WorkspaceDocument.cpp src/WorkspaceDocument.h src/ExternalBackupStore.cpp)
  target_include_directories(gsw_pump_check PRIVATE src)
  target_link_libraries(gsw_pump_check PRIVATE gsw_project_package gsw_text_points
    gsw_e57 E57Format Qt6::Core Qt6::Gui)
endfunction()
cmake_language(DEFER CALL gsw_add_pump_check)
