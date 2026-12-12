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
  test_materials
  test_particle_groups
  test_global_settings
  test_solver_settings
  test_particles_settings
  test_volumetric_source_filling
  test_memory_manager
  test_quantities_and_outputs
  test_timestep
  test_simulation
  test_neighbor_search
  test_sph_density
  test_data_bag
  test_geometries
  test_triangle_mesh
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

# This test also opens the output files with HDF5 itself, to check their layout.
target_link_libraries(test_quantities_and_outputs PRIVATE ${PPG_HDF5_CPP})

# The only test that reads examples/: it checks that every example still loads.
target_compile_definitions(test_examples_are_valid PRIVATE
  PPG_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)

# Tests that use VTK (they build the 3D scene; one renders it off screen).
foreach(test IN ITEMS test_post_processor_boxes test_post_processor_domain_ruler
                     test_post_processor_particles test_post_processor_geometries test_video)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} PRIVATE
    ppg_postprocessor_lib
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain
  )
  ppg_enable_vtk(${test})
  catch_discover_tests(${test} DISCOVERY_MODE PRE_TEST)
endforeach()

# Tests of our own Qt widgets. They create a QApplication on Qt's "minimal" platform (no screen
# needed, no window opens), which they load from vcpkg's Qt plugins folder.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(PPG_QT_PLUGIN_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/Qt6/plugins")
else()
  set(PPG_QT_PLUGIN_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/Qt6/plugins")
endif()
add_executable(test_mixed_value_spin_box test_mixed_value_spin_box.cpp)
target_link_libraries(test_mixed_value_spin_box PRIVATE ppg_gui_widgets Catch2::Catch2WithMain)
target_compile_definitions(test_mixed_value_spin_box PRIVATE
  PPG_QT_PLUGIN_DIR="${PPG_QT_PLUGIN_DIR}"
)
catch_discover_tests(test_mixed_value_spin_box DISCOVERY_MODE PRE_TEST)

# Reads the STL files of test_geometries
target_compile_definitions(test_post_processor_geometries PRIVATE
  PPG_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test_post_processor_geometries"
)

# The video test reads its MP4 files back with Media Foundation, as a player would
target_link_libraries(test_video PRIVATE mfplat mfreadwrite mfuuid ole32)
