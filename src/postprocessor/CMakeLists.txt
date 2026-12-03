add_library(ppg_postprocessor_lib STATIC
  box_geometry.cpp
  box_geometry.h
  mp4_writer.cpp
  mp4_writer.h
  ruler_geometry.cpp
  ruler_geometry.h
  particles_playground_post_processor.cpp
  particles_playground_post_processor.h
)

# Allows #include <postprocessor/...>
target_include_directories(ppg_postprocessor_lib PUBLIC ${CMAKE_SOURCE_DIR}/src)
# Media Foundation (Windows): the MP4 videos of the playback bar
target_link_libraries(ppg_postprocessor_lib PUBLIC ppg_solver ${VTK_LIBRARIES}
                                            PRIVATE mfplat mfreadwrite mfuuid ole32)

# The executable: ppg_postprocessor <configuration_file.json>
add_executable(ppg_postprocessor main.cpp)
target_link_libraries(ppg_postprocessor PRIVATE ppg_postprocessor_lib)
ppg_enable_vtk(ppg_postprocessor)
