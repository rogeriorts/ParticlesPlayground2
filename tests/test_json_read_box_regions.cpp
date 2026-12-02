#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <solver/particles_playground_solver.h>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <catch2/catch_test_macros.hpp>

namespace fs = std::filesystem;
using Catch::Approx;
using nlohmann::json;

namespace
{
json make_real3_json(double x, double y, double z)
{
    json j;
    j["x"] = x;
    j["y"] = y;
    j["z"] = z;
    return j;
}

// Writes the json to a temporary file, loads it in a new solver and returns the solver.
ParticlesPlaygroundSolver load_solver(const json &options, const std::string &test_name)
{
    const fs::path test_dir = fs::temp_directory_path() / ("ppg2_" + test_name);
    fs::remove_all(test_dir);
    fs::create_directories(test_dir);
    const fs::path json_path = test_dir / "options.json";

    std::ofstream out_file(json_path);
    out_file << options.dump(4); // Pretty-print with 4-space indent
    out_file.close();

    ParticlesPlaygroundSolver solver;
    try
    {
        solver.read_configuration_file(json_path);
    }
    catch (...)
    {
        fs::remove_all(test_dir);
        throw;
    }
    fs::remove_all(test_dir);
    return solver;
}

void check_box(const PlaygroundSmartBoxDefinition &box, const std::string &name, Real3 center,
               Real3 dimensions, Real3 lower, Real3 upper)
{
    CHECK(box.get_name() == name);
    CHECK(box.get_is_defined());
    CHECK(box.get_box_center().x == Approx(center.x));
    CHECK(box.get_box_center().y == Approx(center.y));
    CHECK(box.get_box_center().z == Approx(center.z));
    CHECK(box.get_box_dimensions().x == Approx(dimensions.x));
    CHECK(box.get_box_dimensions().y == Approx(dimensions.y));
    CHECK(box.get_box_dimensions().z == Approx(dimensions.z));
    CHECK(box.get_box_lower_bounds().x == Approx(lower.x));
    CHECK(box.get_box_lower_bounds().y == Approx(lower.y));
    CHECK(box.get_box_lower_bounds().z == Approx(lower.z));
    CHECK(box.get_box_upper_bounds().x == Approx(upper.x));
    CHECK(box.get_box_upper_bounds().y == Approx(upper.y));
    CHECK(box.get_box_upper_bounds().z == Approx(upper.z));
}

json options_with_boxes(const json &boxes)
{
    json options;
    options["project_name"] = "box_test";
    options["box_regions"] = boxes;
    return options;
}
} // namespace

TEST_CASE("solver reads 3 box regions defined by center/dimensions and by limits")
{
    json box_a; // center and dimensions
    box_a["name"] = "inlet";
    box_a["center"] = make_real3_json(1.0, 2.0, 3.0);
    box_a["dimensions"] = make_real3_json(2.0, 4.0, 6.0);

    json box_b; // lower and upper limits
    box_b["name"] = "fluid block";
    box_b["lower_limit"] = make_real3_json(-1.0, -2.0, -3.0);
    box_b["upper_limit"] = make_real3_json(3.0, 2.0, 1.0);

    json box_c; // another one with limits, mixing negative and positive coordinates
    box_c["name"] = "outlet_3";
    box_c["lower_limit"] = make_real3_json(-0.5, 0.0, 10.0);
    box_c["upper_limit"] = make_real3_json(0.5, 1.0, 12.0);

    const ParticlesPlaygroundSolver solver =
        load_solver(options_with_boxes(json::array({box_a, box_b, box_c})), "three_boxes");

    CHECK(solver.get_project_name() == "box_test");
    const auto &boxes = solver.get_box_regions();
    REQUIRE(boxes.size() == 3);

    check_box(boxes[0], "inlet", {1, 2, 3}, {2, 4, 6}, {0, 0, 0}, {2, 4, 6});
    check_box(boxes[1], "fluid block", {1, 0, -1}, {4, 4, 4}, {-1, -2, -3}, {3, 2, 1});
    check_box(boxes[2], "outlet_3", {0, 0.5, 11}, {1, 1, 2}, {-0.5, 0, 10}, {0.5, 1, 12});
}

TEST_CASE("solver has no box regions when box_regions is not in the json")
{
    json options;
    options["project_name"] = "no_boxes";

    const ParticlesPlaygroundSolver solver = load_solver(options, "no_boxes");

    CHECK(solver.get_box_regions().empty());
}

TEST_CASE("solver rejects invalid box regions")
{
    json box;
    box["name"] = "invalid_box"; // the name is valid: these sections fail for another reason

    SECTION("box defined with both forms")
    {
        box["center"] = make_real3_json(0, 0, 0);
        box["dimensions"] = make_real3_json(1, 1, 1);
        box["lower_limit"] = make_real3_json(-1, -1, -1);
        box["upper_limit"] = make_real3_json(1, 1, 1);
    }
    SECTION("box defined with neither form")
    {
        // only the name, no geometry
        CHECK(box.size() == 1);
    }
    SECTION("center without dimensions")
    {
        box["center"] = make_real3_json(0, 0, 0);
    }
    SECTION("non positive dimensions")
    {
        box["center"] = make_real3_json(0, 0, 0);
        box["dimensions"] = make_real3_json(1, 0, 1);
    }
    SECTION("upper limit below lower limit")
    {
        box["lower_limit"] = make_real3_json(0, 0, 0);
        box["upper_limit"] = make_real3_json(1, -1, 1);
    }

    CHECK_THROWS_AS(load_solver(options_with_boxes(json::array({box})), "invalid_box"),
                    std::exception);
}

TEST_CASE("solver rejects a box region with a missing, empty or non text name")
{
    // valid geometry, so only the name can be the problem
    json box;
    box["center"] = make_real3_json(0, 0, 0);
    box["dimensions"] = make_real3_json(1, 1, 1);

    SECTION("no name")
    {
        CHECK(!box.contains("name"));
    }
    SECTION("empty name")
    {
        box["name"] = "";
    }
    SECTION("name is a number")
    {
        box["name"] = 42;
    }

    CHECK_THROWS_AS(load_solver(options_with_boxes(json::array({box})), "invalid_name"),
                    std::runtime_error);
}

TEST_CASE("the error for a box without a name says which box and what is wrong")
{
    json good_box;
    good_box["name"] = "first";
    good_box["center"] = make_real3_json(0, 0, 0);
    good_box["dimensions"] = make_real3_json(1, 1, 1);

    json no_name_box;
    no_name_box["center"] = make_real3_json(0, 0, 0);
    no_name_box["dimensions"] = make_real3_json(1, 1, 1);

    using Catch::Matchers::ContainsSubstring;
    CHECK_THROWS_WITH(
        load_solver(options_with_boxes(json::array({good_box, no_name_box})), "name_message"),
        ContainsSubstring("box_regions[1]") && ContainsSubstring("name"));
}
