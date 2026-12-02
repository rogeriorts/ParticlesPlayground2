add_library(ppg_configuration STATIC
  configuration_read_report.cpp
  configuration_read_report.h
  particles_playground_configuration.cpp
  particles_playground_configuration.h
  ../data/math_operations.h
  ../data/playground_smart_box_definition.h
)

# Allows #include <configuration/...> and #include <data/...>
target_include_directories(ppg_configuration PUBLIC ${CMAKE_SOURCE_DIR}/src)

# CUDA headers are needed for Real3 (double3 / float3). The json library stays private: it is
# only used in the .cpp.
target_link_libraries(ppg_configuration
  PUBLIC CUDA::toolkit
  PRIVATE nlohmann_json::nlohmann_json
)

if(PPG_SINGLE_PRECISION)
  target_compile_definitions(ppg_configuration PUBLIC USE_SOLVER_SINGLE_PRECISION)
endif()
