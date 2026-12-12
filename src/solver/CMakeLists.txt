add_library(ppg_solver STATIC
  geometry_import.cpp
  geometry_import.h
  io_manager.cpp
  io_manager.h
  memory_manager.cpp
  memory_manager.h
  neighbor_grid.cpp
  neighbor_grid.h
  neighbor_search.cpp
  neighbor_search.h
  particle_initialization_helper.h
  particles_playground_solver.cpp
  particles_playground_solver.h
  quantities_manager.h
  sph_density.cpp
  sph_density.h
  stl_file.cpp
  stl_file.h
  timestep.cpp
  timestep.h
  triangle_mesh.cpp
  triangle_mesh.h
  vertex_search.cpp
  vertex_search.h
  volumetric_source_filling.cpp
  volumetric_source_filling.h
)

# Allows #include <solver/...>. The configuration library brings Real3 (CUDA headers) and the
# reading / writing of the configuration file.
target_include_directories(ppg_solver PUBLIC ${CMAKE_SOURCE_DIR}/src)
# CUDA runtime (static): the memory manager allocates and copies GPU memory. HDF5 stays private:
# only io_manager.cpp uses it.
target_link_libraries(ppg_solver PUBLIC ppg_configuration ppg_kernels CUDA::cudart_static
                                 PRIVATE ${PPG_HDF5_CPP})
