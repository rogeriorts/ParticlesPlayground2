#include <algorithm>
#include <filesystem>
#include <solver/particles_playground_solver.h>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

// PPG_EXAMPLES_DIR is set by tests/CMakeLists.txt.
//
// examples/ holds starting points for users and developers, free to change. This is the only
// test that reads it, and it only checks that every example still loads. Tests that need a
// configuration file keep their own copy in tests/<test name>/.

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
    REQUIRE(!files.empty());

    for (const fs::path &file : files)
    {
        INFO("example file: " << file.filename().string());
        ParticlesPlaygroundSolver solver;
        CHECK_NOTHROW(solver.read_configuration_file(file));
        CHECK(!solver.get_project_name().empty());
    }
}
