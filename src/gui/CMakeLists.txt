# Widgets of our own (tested with a QApplication, without showing a window)
add_library(ppg_gui_widgets STATIC
  mixed_value_spin_box.cpp
  mixed_value_spin_box.h
)
target_include_directories(ppg_gui_widgets PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ppg_gui_widgets PUBLIC Qt6::Widgets)

# UI logic without Qt (tested without opening a window)
add_library(ppg_gui_core STATIC
  configuration_document.cpp
  configuration_document.h
  session_log.cpp
  session_log.h
)
target_include_directories(ppg_gui_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
# ppg_solver: reading the STL files of the geometries
target_link_libraries(ppg_gui_core PUBLIC ppg_configuration ppg_solver)

# The Qt application: ppg_gui [configuration_file.json]
add_executable(ppg_gui WIN32
  grip_splitter.cpp
  grip_splitter.h
  main.cpp
  main_window.cpp
  main_window.h
)
set_target_properties(ppg_gui PROPERTIES AUTOMOC ON)
target_link_libraries(ppg_gui PRIVATE
  ppg_gui_core
  ppg_gui_widgets
  ppg_postprocessor_lib
  Qt6::Widgets
  Qt6::OpenGLWidgets
)
ppg_enable_vtk(ppg_gui)

# Qt loads its platform plugin (qwindows.dll) and style plugins at run time from folders next to
# the executable. vcpkg copies the Qt and VTK DLLs, but not the plugins, so copy them here.
set(PPG_QT_PLUGINS_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}$<$<CONFIG:Debug>:/debug>/Qt6/plugins")
add_custom_command(TARGET ppg_gui POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${PPG_QT_PLUGINS_DIR}/platforms" "$<TARGET_FILE_DIR:ppg_gui>/platforms"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${PPG_QT_PLUGINS_DIR}/styles" "$<TARGET_FILE_DIR:ppg_gui>/styles"
  VERBATIM
)
