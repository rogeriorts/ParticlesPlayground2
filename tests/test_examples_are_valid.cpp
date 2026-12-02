#include <algorithm>
#include <filesystem>
#include <solver/particles_playground_solver.h>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

// PPG_EXAMPLES_DIR is set by tests/CMakeLists.txt

namespace fs = std::filesystem;

namespace
{
std::vector<fs::path> example_files()
{
    std::vector<fs::path> files;
    for (const auto &entry : fs::directory_iterator(PPG_EXAMPLES_DIR))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".json")
        {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}
} // namespace

TEST_CASE("every example configuration file in examples/ can be read by the solver")
{
    const std::vector<fs::path> files = example_files();
    REQUIRE(files.size() >= 4);

    for (const fs::path &file : files)
    {
        INFO("example file: " << file.filename().string());
        ParticlesPlaygroundSolver solver;
        CHECK_NOTHROW(solver.read_configuration_file(file));
        CHECK(!solver.get_project_name().empty());
    }
}

TEST_CASE("the example files define the boxes they say they do")
{
    ParticlesPlaygroundSolver solver;

    SECTION("minimal has no boxes")
    {
        solver.read_configuration_file(fs::path(PPG_EXAMPLES_DIR) / "01_minimal.json");
        CHECK(solver.get_box_regions().empty());
    }
    SECTION("three boxes")
    {
        solver.read_configuration_file(fs::path(PPG_EXAMPLES_DIR) / "02_three_boxes.json");
        REQUIRE(solver.get_box_regions().size() == 3);
        CHECK(solver.get_box_regions().at(0).get_name() == "inlet");
    }
    SECTION("dam break")
    {
        solver.read_configuration_file(fs::path(PPG_EXAMPLES_DIR) / "03_dam_break_3d.json");
        REQUIRE(solver.get_box_regions().size() == 3);
        CHECK(solver.get_box_regions().at(0).get_name() == "tank");
        REQUIRE(solver.has_domain());
        CHECK(solver.get_domain().get_name() == "tank");
    }
    SECTION("both ways to define a box")
    {
        solver.read_configuration_file(fs::path(PPG_EXAMPLES_DIR) /
                                       "04_both_ways_to_define_a_box.json");
        CHECK(solver.get_box_regions().size() == 5);
    }
}
