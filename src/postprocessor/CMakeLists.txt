add_library(ppg_postprocessor_lib STATIC
  box_geometry.cpp
  box_geometry.h
  ruler_geometry.cpp
  ruler_geometry.h
  particles_playground_post_processor.cpp
  particles_playground_post_processor.h
)

# Allows #include <postprocessor/...>
target_include_directories(ppg_postprocessor_lib PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ppg_postprocessor_lib PUBLIC ppg_solver ${VTK_LIBRARIES})

# The executable: ppg_postprocessor <configuration_file.json>
add_executable(ppg_postprocessor main.cpp)
target_link_libraries(ppg_postprocessor PRIVATE ppg_postprocessor_lib)
ppg_enable_vtk(ppg_postprocessor)
