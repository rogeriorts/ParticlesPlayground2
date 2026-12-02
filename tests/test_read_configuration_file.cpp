#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <solver/particles_playground_solver.h>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

namespace fs = std::filesystem;
using nlohmann::json;

TEST_CASE("solver reads project_name from a json file")
{
    const fs::path test_dir = fs::temp_directory_path() / "ppg2_test_json_read_configuration_file";
    fs::remove_all(test_dir);
    fs::create_directories(test_dir);
    const fs::path json_path = test_dir / "options.json";

    json j_out;
    j_out["project_name"] = "my_first_project";

    std::ofstream out_file(json_path);
    out_file << j_out.dump(4); // Pretty-print with 4-space indent
    out_file.close();

    ParticlesPlaygroundSolver solver;
    CHECK(solver.get_project_name().empty());

    solver.read_configuration_file(json_path);

    CHECK(solver.get_project_name() == "my_first_project");

    fs::remove_all(test_dir);
}

TEST_CASE("solver keeps its previous state when reading an invalid configuration file")
{
    const fs::path test_dir = fs::temp_directory_path() / "ppg2_test_json_unchanged_on_error";
    fs::remove_all(test_dir);
    fs::create_directories(test_dir);

    const auto write_json = [&test_dir](const std::string &file_name, const json &content)
    {
        const fs::path path = test_dir / file_name;
        std::ofstream out_file(path);
        out_file << content.dump(4);
        return path;
    };

    json good;
    good["project_name"] = "good_project";

    // valid project_name, but the box is invalid (no dimensions)
    json bad;
    bad["project_name"] = "bad_project";
    bad["box_regions"] =
        json::array({json{{"name", "box"}, {"center", {{"x", 0}, {"y", 0}, {"z", 0}}}}});

    ParticlesPlaygroundSolver solver;
    solver.read_configuration_file(write_json("good.json", good));
    REQUIRE(solver.get_project_name() == "good_project");

    CHECK_THROWS(solver.read_configuration_file(write_json("bad.json", bad)));

    CHECK(solver.get_project_name() == "good_project");
    CHECK(solver.get_box_regions().empty());

    fs::remove_all(test_dir);
}

TEST_CASE("solver throws when the configuration file does not exist")
{
    ParticlesPlaygroundSolver solver;
    CHECK_THROWS_AS(solver.read_configuration_file("this_file_does_not_exist.json"),
                    std::runtime_error);
}
