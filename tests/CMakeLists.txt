include(Catch)

list(APPEND TESTS_LIST
  test_read_configuration_file
  test_json_read_box_regions
  test_json_read_domain
  test_docs_cover_options
  test_examples_are_valid
  test_configuration_edit_and_write
  test_configuration_document
  test_configuration_read_report
  test_session_log
  test_volumetric_sources
)

foreach(test IN LISTS TESTS_LIST)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} PRIVATE
    ppg_solver
    ppg_gui_core
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain
  )
  # Files a test reads (configuration files...) live in tests/<test name>/, never in examples/.
  target_compile_definitions(${test} PRIVATE
    PPG_DOCS_DIR="${CMAKE_SOURCE_DIR}/docs"
    PPG_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/${test}"
  )
  # Registers every TEST_CASE as its own ctest entry.
  catch_discover_tests(${test} DISCOVERY_MODE PRE_TEST)
endforeach()

# The only test that reads examples/: it checks that every example still loads.
target_compile_definitions(test_examples_are_valid PRIVATE
  PPG_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)

# Tests that use VTK (they build the 3D scene; one renders it off screen).
foreach(test IN ITEMS test_post_processor_boxes test_post_processor_domain_ruler)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} PRIVATE
    ppg_postprocessor_lib
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain
  )
  ppg_enable_vtk(${test})
  catch_discover_tests(${test} DISCOVERY_MODE PRE_TEST)
endforeach()
