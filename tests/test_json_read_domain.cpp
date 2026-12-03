#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <solver/particles_playground_solver.h>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace fs = std::filesystem;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;

namespace
{
json box_json(const std::string &name, double lower, double upper)
{
    json box;
    box["name"] = name;
    box["lower_limit"] = {{"x", lower}, {"y", lower}, {"z", lower}};
    box["upper_limit"] = {{"x", upper}, {"y", upper}, {"z", upper}};
    return box;
}

// The domain as written in the configuration file: { "box_region": "<name>" }
json domain_json(const std::string &box_name)
{
    return {{"box_region", box_name}};
}

// A configuration file with three boxes: "tank" (0 to 10), "fluid" (1 to 2), "obstacle" (5 to 6).
json configuration_with_boxes()
{
    json configuration;
    configuration["project_name"] = "domain_test";
    configuration["box_regions"] = json::array({
        box_json("tank", 0.0, 10.0),
        box_json("fluid", 1.0, 2.0),
        box_json("obstacle", 5.0, 6.0),
    });
    return configuration;
}

// Writes the configuration to a temporary file and returns its path.
fs::path write_temporary(const json &configuration, const std::string &test_name)
{
    const fs::path test_dir = fs::temp_directory_path() / ("ppg2_domain_" + test_name);
    fs::remove_all(test_dir);
    fs::create_directories(test_dir);
    const fs::path json_path = test_dir / "configuration.json";
    std::ofstream out_file(json_path);
    out_file << configuration.dump(4);
    return json_path;
}

// Writes the configuration to a temporary file and reads it into the solver.
void read_into(ParticlesPlaygroundSolver &solver, const json &configuration,
               const std::string &test_name)
{
    solver.read_configuration_file(write_temporary(configuration, test_name));
}

// Writes the configuration to a temporary file and reads it as a configuration.
ParticlesPlaygroundConfiguration read_configuration(const json &configuration,
                                                    const std::string &test_name)
{
    return ParticlesPlaygroundConfiguration::read_file(write_temporary(configuration, test_name));
}
} // namespace

TEST_CASE("solver reads the domain as the box with the given name")
{
    json configuration = configuration_with_boxes();
    configuration["domain"] = domain_json("tank");

    ParticlesPlaygroundSolver solver;
    read_into(solver, configuration, "valid");

    REQUIRE(solver.has_domain());
    const PlaygroundSmartBoxDefinition &domain = solver.get_domain();
    CHECK(domain.get_name() == "tank");
    CHECK(domain.get_box_lower_bounds().x == Approx(0.0));
    CHECK(domain.get_box_lower_bounds().y == Approx(0.0));
    CHECK(domain.get_box_lower_bounds().z == Approx(0.0));
    CHECK(domain.get_box_upper_bounds().x == Approx(10.0));
    CHECK(domain.get_box_upper_bounds().y == Approx(10.0));
    CHECK(domain.get_box_upper_bounds().z == Approx(10.0));

    // The domain box is still one of the box regions
    CHECK(solver.get_box_regions().size() == 3);
}

TEST_CASE("the domain can be any of the boxes, not only the first one")
{
    json configuration = configuration_with_boxes();
    configuration["domain"] = domain_json("obstacle");

    ParticlesPlaygroundSolver solver;
    read_into(solver, configuration, "last_box");

    REQUIRE(solver.has_domain());
    CHECK(solver.get_domain().get_name() == "obstacle");
    CHECK(solver.get_domain().get_box_center().x == Approx(5.5));
}

TEST_CASE("solver has no domain when the domain key is not in the configuration file")
{
    ParticlesPlaygroundSolver solver;
    read_into(solver, configuration_with_boxes(), "absent");

    CHECK(!solver.has_domain());
    CHECK(!solver.get_domain().get_is_defined());
}

TEST_CASE("solver rejects a domain that does not name an existing box")
{
    json configuration = configuration_with_boxes();
    ParticlesPlaygroundSolver solver;

    SECTION("unknown box name")
    {
        configuration["domain"] = domain_json("not_a_box");
        CHECK_THROWS_WITH(read_into(solver, configuration, "unknown"),
                          ContainsSubstring("domain") && ContainsSubstring("not_a_box"));
    }
    SECTION("names are case sensitive")
    {
        configuration["domain"] = domain_json("Tank");
        CHECK_THROWS_AS(read_into(solver, configuration, "case"), std::runtime_error);
    }
    SECTION("box_region is not text")
    {
        configuration["domain"] = {{"box_region", 3}};
        CHECK_THROWS_WITH(read_into(solver, configuration, "not_text"),
                          ContainsSubstring("domain") && ContainsSubstring("box_region"));
    }
    SECTION("box_region is missing")
    {
        configuration["domain"] = {{"visualization_settings", {{"ruler_divisions", 4}}}};
        CHECK_THROWS_WITH(read_into(solver, configuration, "no_box_region"),
                          ContainsSubstring("\"box_region\" is missing"));
    }
    SECTION("domain written as a plain name (the old form) explains the new form")
    {
        configuration["domain"] = "tank";
        CHECK_THROWS_WITH(read_into(solver, configuration, "old_form"),
                          ContainsSubstring("domain") && ContainsSubstring("box_region"));
    }
    SECTION("there are no box regions at all")
    {
        configuration.erase("box_regions");
        configuration["domain"] = domain_json("tank");
        CHECK_THROWS_AS(read_into(solver, configuration, "no_boxes"), std::runtime_error);
    }
}

TEST_CASE("a failed domain keeps the previous state of the solver")
{
    json good = configuration_with_boxes();
    good["domain"] = domain_json("fluid");

    json bad = configuration_with_boxes();
    bad["project_name"] = "other";
    bad["domain"] = domain_json("missing");

    ParticlesPlaygroundSolver solver;
    read_into(solver, good, "keep_good");
    CHECK_THROWS(read_into(solver, bad, "keep_bad"));

    CHECK(solver.get_project_name() == "domain_test");
    REQUIRE(solver.has_domain());
    CHECK(solver.get_domain().get_name() == "fluid");
}

TEST_CASE("box names must be unique, because the domain refers to a box by its name")
{
    json configuration = configuration_with_boxes();
    configuration["box_regions"].push_back(box_json("fluid", 3.0, 4.0)); // box_regions[3]

    ParticlesPlaygroundSolver solver;
    CHECK_THROWS_WITH(read_into(solver, configuration, "duplicate"),
                      ContainsSubstring("box_regions[3]") && ContainsSubstring("\"fluid\"") &&
                          ContainsSubstring("box_regions[1]"));
}

TEST_CASE("the ruler of the domain has 10 divisions unless ruler_divisions says otherwise")
{
    json configuration = configuration_with_boxes();

    SECTION("not given: the default")
    {
        configuration["domain"] = domain_json("tank");
        CHECK(read_configuration(configuration, "ruler_default").get_domain_ruler_divisions() ==
              ParticlesPlaygroundConfiguration::default_ruler_divisions);
        CHECK(ParticlesPlaygroundConfiguration::default_ruler_divisions == 10);
    }
    SECTION("given")
    {
        configuration["domain"] = {
            {"box_region", "tank"},
            {"visualization_settings", {{"ruler_divisions", 4}}},
        };
        CHECK(read_configuration(configuration, "ruler_given").get_domain_ruler_divisions() == 4);
    }
    SECTION("the limits are allowed")
    {
        configuration["domain"] = {
            {"box_region", "tank"},
            {"visualization_settings", {{"ruler_divisions", 1}}},
        };
        CHECK(read_configuration(configuration, "ruler_one").get_domain_ruler_divisions() == 1);
        configuration["domain"]["visualization_settings"]["ruler_divisions"] =
            ParticlesPlaygroundConfiguration::max_ruler_divisions;
        CHECK(read_configuration(configuration, "ruler_max").get_domain_ruler_divisions() ==
              ParticlesPlaygroundConfiguration::max_ruler_divisions);
    }
}

TEST_CASE("ruler_divisions must be a whole number from 1 to 100")
{
    json configuration = configuration_with_boxes();
    configuration["domain"] = domain_json("tank");
    const auto rule = ContainsSubstring("\"ruler_divisions\" must be a whole number from 1 to 100");

    SECTION("zero")
    {
        configuration["domain"]["visualization_settings"]["ruler_divisions"] = 0;
        CHECK_THROWS_WITH(read_configuration(configuration, "ruler_zero"), rule);
    }
    SECTION("negative")
    {
        configuration["domain"]["visualization_settings"]["ruler_divisions"] = -3;
        CHECK_THROWS_WITH(read_configuration(configuration, "ruler_negative"), rule);
    }
    SECTION("too many")
    {
        configuration["domain"]["visualization_settings"]["ruler_divisions"] = 101;
        CHECK_THROWS_WITH(read_configuration(configuration, "ruler_too_many"), rule);
    }
    SECTION("not a whole number")
    {
        configuration["domain"]["visualization_settings"]["ruler_divisions"] = 2.5;
        CHECK_THROWS_WITH(read_configuration(configuration, "ruler_fraction"), rule);
    }
    SECTION("text")
    {
        configuration["domain"]["visualization_settings"]["ruler_divisions"] = "5";
        CHECK_THROWS_WITH(read_configuration(configuration, "ruler_text"), rule);
    }
}

TEST_CASE("setting the ruler divisions checks the value and changes nothing on error")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_domain_ruler_divisions(7);
    CHECK(configuration.get_domain_ruler_divisions() == 7);

    CHECK_THROWS_AS(configuration.set_domain_ruler_divisions(0), std::runtime_error);
    CHECK_THROWS_AS(configuration.set_domain_ruler_divisions(101), std::runtime_error);
    CHECK(configuration.get_domain_ruler_divisions() == 7);
}

TEST_CASE("visualization settings of the domain are inside visualization_settings")
{
    json configuration = configuration_with_boxes();

    SECTION("visualization_settings can be left out: every visualization setting has a default")
    {
        configuration["domain"] = domain_json("tank");
        CHECK(read_configuration(configuration, "vis_absent").get_domain_ruler_divisions() == 10);
    }
    SECTION("ruler_divisions next to box_region is refused, with a hint")
    {
        configuration["domain"] = {{"box_region", "tank"}, {"ruler_divisions", 4}};
        CHECK_THROWS_WITH(read_configuration(configuration, "vis_misplaced"),
                          ContainsSubstring("\"ruler_divisions\" only changes the 3D view") &&
                              ContainsSubstring("visualization_settings"));
    }
    SECTION("visualization_settings must be an object")
    {
        configuration["domain"] = {{"box_region", "tank"}, {"visualization_settings", 4}};
        CHECK_THROWS_WITH(read_configuration(configuration, "vis_not_object"),
                          ContainsSubstring("domain: \"visualization_settings\" must be written "
                                            "between braces"));
    }
}

TEST_CASE("the options that must have visualization settings are listed")
{
    CHECK(ParticlesPlaygroundConfiguration::options_with_visualization_settings() ==
          std::vector<std::string>{"domain", "particles"});
}

TEST_CASE("reading completes missing visualization settings with their default values")
{
    json configuration = configuration_with_boxes();
    std::vector<std::string> added{"left over from before"};

    SECTION("no visualization_settings at all")
    {
        configuration["domain"] = domain_json("tank");
        const auto read = ParticlesPlaygroundConfiguration::read_file(
            write_temporary(configuration, "complete_absent"), added);
        CHECK(read.get_domain_ruler_divisions() == 10);
        CHECK(added ==
              std::vector<std::string>{"domain > visualization_settings > ruler_divisions = 10"});
    }
    SECTION("an empty visualization_settings")
    {
        configuration["domain"] = {
            {"box_region", "tank"},
            {"visualization_settings", json::object()},
        };
        (void)ParticlesPlaygroundConfiguration::read_file(
            write_temporary(configuration, "complete_empty"), added);
        CHECK(added ==
              std::vector<std::string>{"domain > visualization_settings > ruler_divisions = 10"});
    }
    SECTION("nothing is missing: nothing is added, and the given value is kept")
    {
        configuration["domain"] = {
            {"box_region", "tank"},
            {"visualization_settings", {{"ruler_divisions", 3}}},
        };
        const auto read = ParticlesPlaygroundConfiguration::read_file(
            write_temporary(configuration, "complete_full"), added);
        CHECK(read.get_domain_ruler_divisions() == 3);
        CHECK(added.empty());
    }
    SECTION("no domain in the file: there is nothing to complete")
    {
        (void)ParticlesPlaygroundConfiguration::read_file(
            write_temporary(configuration, "complete_no_domain"), added);
        CHECK(added.empty());
    }
    SECTION("a file with an error leaves the list as it was")
    {
        configuration["domain"] = domain_json("missing box");
        CHECK_THROWS(ParticlesPlaygroundConfiguration::read_file(
            write_temporary(configuration, "complete_error"), added));
        CHECK(added == std::vector<std::string>{"left over from before"});
    }
}

TEST_CASE("completed visualization settings are written when the file is saved")
{
    json configuration = configuration_with_boxes();
    configuration["domain"] = domain_json("tank");
    const fs::path path = write_temporary(configuration, "complete_write");

    ParticlesPlaygroundConfiguration::read_file(path).write_file(path);

    std::ifstream file(path);
    const json written = json::parse(file);
    CHECK(written.at("domain").at("visualization_settings").at("ruler_divisions") == 10);
}
