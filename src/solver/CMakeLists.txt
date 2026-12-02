add_library(ppg_solver STATIC
  particles_playground_solver.cpp
  particles_playground_solver.h
  ../data/math_operations.h
  ../data/playground_smart_box_definition.h
)

# Allows #include <solver/particles_playground_solver.h> and #include <data/...>
target_include_directories(ppg_solver PUBLIC ${CMAKE_SOURCE_DIR}/src)

# CUDA headers are needed for Real3 (double3 / float3).
target_link_libraries(ppg_solver
  PUBLIC CUDA::toolkit
  PRIVATE nlohmann_json::nlohmann_json
)

if(PPG_SINGLE_PRECISION)
  target_compile_definitions(ppg_solver PUBLIC USE_SOLVER_SINGLE_PRECISION)
endif()
