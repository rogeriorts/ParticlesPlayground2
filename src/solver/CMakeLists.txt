add_library(ppg_solver STATIC
  particles_playground_solver.cpp
  particles_playground_solver.h
)

# Allows #include <solver/...>. The configuration library brings Real3 (CUDA headers) and the
# reading / writing of the configuration file.
target_include_directories(ppg_solver PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ppg_solver PUBLIC ppg_configuration)
