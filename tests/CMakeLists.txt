include(Catch)

list(APPEND TESTS_LIST
  test_read_configuration_file
  test_json_read_box_regions
  test_json_read_domain
  test_docs_cover_options
  test_examples_are_valid
)

foreach(test IN LISTS TESTS_LIST)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} PRIVATE
    ppg_solver
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain
  )
  target_compile_definitions(${test} PRIVATE
    PPG_DOCS_DIR="${CMAKE_SOURCE_DIR}/docs"
    PPG_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
  )
  # Registers every TEST_CASE as its own ctest entry.
  catch_discover_tests(${test} DISCOVERY_MODE PRE_TEST)
endforeach()

# Tests that use VTK (they build the 3D scene; one renders it off screen).
add_executable(test_post_processor_boxes test_post_processor_boxes.cpp)
target_link_libraries(test_post_processor_boxes PRIVATE
  ppg_postprocessor_lib
  nlohmann_json::nlohmann_json
  Catch2::Catch2WithMain
)
ppg_enable_vtk(test_post_processor_boxes)
catch_discover_tests(test_post_processor_boxes DISCOVERY_MODE PRE_TEST)
