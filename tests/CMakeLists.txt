include(Catch)

list(APPEND TESTS_LIST
  test_read_configuration_file
  test_json_read_box_regions
  test_docs_cover_options
)

foreach(test IN LISTS TESTS_LIST)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} PRIVATE
    ppg_solver
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain
  )
  target_compile_definitions(${test} PRIVATE PPG_DOCS_DIR="${CMAKE_SOURCE_DIR}/docs")
  # Registers every TEST_CASE as its own ctest entry.
  catch_discover_tests(${test} DISCOVERY_MODE PRE_TEST)
endforeach()
