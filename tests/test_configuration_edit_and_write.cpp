#include <algorithm>
#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <solver/particles_playground_solver.h>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_configuration_edit_and_write/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace
{
PlaygroundSmartBoxDefinition limits_box(const std::string &name, Real3 lower, Real3 upper)
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(name);
    box.set_box_bounds(lower, upper);
    return box;
}

PlaygroundSmartBoxDefinition center_box(const std::string &name, Real3 center, Real3 dimensions)
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(name);
    box.set_center_and_dimensions(center, dimensions);
    return box;
}

// tank (limits), fluid (center), obstacle (limits); the domain is the tank.
ParticlesPlaygroundConfiguration sample_configuration()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("sample");
    configuration.add_box_region(limits_box("tank", {0, 0, 0}, {1.6, 0.8, 0.4}));
    configuration.add_box_region(center_box("fluid", {0.2, 0.3, 0.2}, {0.4, 0.6, 0.4}));
    configuration.add_box_region(limits_box("obstacle", {0.95, 0, 0.15}, {1.05, 0.2, 0.25}));
    configuration.set_domain_name("tank");
    configuration.set_domain_ruler_divisions(4);
    return configuration;
}

fs::path scratch_folder(const std::string &test_name)
{
    const fs::path folder = fs::temp_directory_path() / ("ppg2_configuration_" + test_name);
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

std::string read_text(const fs::path &path)
{
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool same_real3(const Real3 &a, const Real3 &b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void check_same(const ParticlesPlaygroundConfiguration &a,
                const ParticlesPlaygroundConfiguration &b)
{
    CHECK(a.get_project_name() == b.get_project_name());
    CHECK(a.get_domain_name() == b.get_domain_name());
    CHECK(a.get_domain_ruler_divisions() == b.get_domain_ruler_divisions());
    REQUIRE(a.get_box_regions().size() == b.get_box_regions().size());
    for (std::size_t i = 0; i < a.get_box_regions().size(); ++i)
    {
        const auto &box_a = a.get_box_regions().at(i);
        const auto &box_b = b.get_box_regions().at(i);
        INFO("box " << i << " (" << box_a.get_name() << ")");
        CHECK(box_a.get_name() == box_b.get_name());
        CHECK(box_a.get_definition_mode() == box_b.get_definition_mode());
        // numbers are written with full precision, so they come back exactly
        CHECK(same_real3(box_a.get_box_lower_bounds(), box_b.get_box_lower_bounds()));
        CHECK(same_real3(box_a.get_box_upper_bounds(), box_b.get_box_upper_bounds()));
        CHECK(same_real3(box_a.get_box_center(), box_b.get_box_center()));
        CHECK(same_real3(box_a.get_box_dimensions(), box_b.get_box_dimensions()));
    }
}
} // namespace

TEST_CASE("a written configuration file reads back exactly the same")
{
    const fs::path path = scratch_folder("round_trip") / "configuration.json";
    const ParticlesPlaygroundConfiguration original = sample_configuration();

    original.write_file(path);
    const auto read_back = ParticlesPlaygroundConfiguration::read_file(path);

    check_same(original, read_back);
    CHECK(read_back.has_domain());
    CHECK(read_back.get_domain_box().get_name() == "tank");
    CHECK(read_back.get_domain_ruler_divisions() == 4);
}

TEST_CASE("a written configuration file is readable by people and keeps the user's form")
{
    const fs::path path = scratch_folder("readable") / "configuration.json";
    sample_configuration().write_file(path);
    const std::string text = read_text(path);

    // Keys in the fixed order of the project tree: project name, the boxes, then the domain
    const auto project = text.find("\"project_name\"");
    const auto domain = text.find("\"domain\"");
    const auto boxes = text.find("\"box_regions\"");
    REQUIRE(project != std::string::npos);
    REQUIRE(domain != std::string::npos);
    REQUIRE(boxes != std::string::npos);
    CHECK(project < boxes);
    CHECK(boxes < domain);

    // Indented, one key per line
    CHECK(text.find("\n    \"project_name\"") != std::string::npos);

    // The domain holds its simulation setting (box_region) and then its visualization settings
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(text);
    const auto &domain_written = written.at("domain");
    REQUIRE(domain_written.size() == 2);
    CHECK(domain_written.begin().key() == "box_region");
    CHECK(domain_written.at("box_region") == "tank");
    REQUIRE(domain_written.contains("visualization_settings"));
    CHECK(domain_written.at("visualization_settings").size() == 1);
    CHECK(domain_written.at("visualization_settings").at("ruler_divisions") == 4);

    // Each box is written the way it was defined
    const auto &tank = written.at("box_regions").at(0);
    const auto &fluid = written.at("box_regions").at(1);
    CHECK(tank.contains("lower_limit"));
    CHECK(!tank.contains("center"));
    CHECK(fluid.contains("center"));
    CHECK(fluid.contains("dimensions"));
    CHECK(!fluid.contains("lower_limit"));

    // No temporary file is left behind
    CHECK(!fs::exists(fs::path(path.string() + ".tmp")));
}

TEST_CASE("a configuration without boxes and domain writes only the project name and global "
          "settings")
{
    const fs::path path = scratch_folder("minimal") / "configuration.json";
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("minimal");
    configuration.write_file(path);

    const nlohmann::json written = nlohmann::json::parse(read_text(path));
    CHECK(written.size() == 4);
    CHECK(written.at("project_name") == "minimal");
    CHECK(written.contains("global_settings")); // always written, here the defaults
    CHECK(written.contains("solver"));          // the same
    CHECK(written.contains("particles"));       // the same
}

TEST_CASE("every configuration file of this test survives a read, write, read round trip")
{
    const fs::path folder = scratch_folder("round_trip_files");
    int files_checked = 0;
    for (const auto &entry : fs::directory_iterator(PPG_TEST_DATA_DIR))
    {
        if (entry.path().extension() != ".json")
        {
            continue;
        }
        INFO("file " << entry.path().filename().string());
        const auto original = ParticlesPlaygroundConfiguration::read_file(entry.path());
        const fs::path copy = folder / entry.path().filename();
        original.write_file(copy);
        check_same(original, ParticlesPlaygroundConfiguration::read_file(copy));

        // Writing what was read gives the same text again: the format is stable
        const fs::path second_copy = folder / ("again_" + entry.path().filename().string());
        ParticlesPlaygroundConfiguration::read_file(copy).write_file(second_copy);
        CHECK(read_text(copy) == read_text(second_copy));
        ++files_checked;
    }
    // minimal, three boxes, dam break, both ways to define a box
    CHECK(files_checked == 4);
}

TEST_CASE("saving over an existing configuration file replaces it")
{
    const fs::path path = scratch_folder("overwrite") / "configuration.json";
    ParticlesPlaygroundConfiguration configuration = sample_configuration();
    configuration.write_file(path);

    configuration.set_project_name("renamed");
    configuration.write_file(path);

    CHECK(ParticlesPlaygroundConfiguration::read_file(path).get_project_name() == "renamed");
}

TEST_CASE("writing to a folder that does not exist fails with a clear error")
{
    const fs::path path = scratch_folder("bad_folder") / "missing_folder" / "configuration.json";
    CHECK_THROWS_WITH(sample_configuration().write_file(path),
                      ContainsSubstring("Could not write configuration file"));
    CHECK(!fs::exists(path));
}

TEST_CASE("editing a configuration keeps it valid")
{
    ParticlesPlaygroundConfiguration configuration = sample_configuration();

    SECTION("a box name can only be used once")
    {
        CHECK_THROWS_WITH(configuration.add_box_region(limits_box("fluid", {5, 5, 5}, {6, 6, 6})),
                          ContainsSubstring("already used by box_regions[1]"));
        CHECK(configuration.get_box_regions().size() == 3);
    }
    SECTION("a box needs a name and a size")
    {
        CHECK_THROWS(configuration.add_box_region(limits_box("", {0, 0, 0}, {1, 1, 1})));
        PlaygroundSmartBoxDefinition no_size;
        no_size.set_name("no_size");
        CHECK_THROWS_WITH(configuration.add_box_region(no_size), ContainsSubstring("no size"));
        CHECK(configuration.get_box_regions().size() == 3);
    }
    SECTION("a box can be changed and keep its own name")
    {
        configuration.replace_box_region(1, limits_box("fluid", {0, 0, 0}, {0.5, 0.5, 0.5}));
        CHECK(configuration.get_box_regions().at(1).get_box_upper_bounds().x == 0.5);
    }
    SECTION("a box cannot take the name of another box")
    {
        CHECK_THROWS(configuration.replace_box_region(1, limits_box("tank", {0, 0, 0}, {1, 1, 1})));
        CHECK(configuration.get_box_regions().at(1).get_name() == "fluid");
    }
    SECTION("renaming the domain box keeps it as the domain")
    {
        configuration.replace_box_region(0, limits_box("big tank", {0, 0, 0}, {2, 1, 1}));
        CHECK(configuration.get_domain_name() == "big tank");
        CHECK(configuration.get_domain_box().get_box_upper_bounds().x == 2.0);
    }
    SECTION("removing the domain box removes the domain")
    {
        configuration.remove_box_region(0);
        CHECK(!configuration.has_domain());
        CHECK(!configuration.get_domain_box().get_is_defined());
        CHECK(configuration.get_box_regions().size() == 2);
    }
    SECTION("removing another box keeps the domain")
    {
        configuration.remove_box_region(2);
        CHECK(configuration.get_domain_name() == "tank");
    }
    SECTION("bad box numbers are rejected")
    {
        CHECK_THROWS_AS(configuration.remove_box_region(3), std::out_of_range);
        CHECK_THROWS_AS(configuration.replace_box_region(7, limits_box("x", {0, 0, 0}, {1, 1, 1})),
                        std::out_of_range);
    }
    SECTION("the domain must name an existing box, and can be removed")
    {
        CHECK_THROWS_WITH(configuration.set_domain_name("nope"), ContainsSubstring("nope"));
        CHECK(configuration.get_domain_name() == "tank");
        configuration.set_domain_name("obstacle");
        CHECK(configuration.get_domain_name() == "obstacle");
        configuration.set_domain_name("");
        CHECK(!configuration.has_domain());
    }
    SECTION("boxes can be found by name")
    {
        CHECK(configuration.find_box_region("obstacle") == std::optional<std::size_t>{2});
        CHECK(!configuration.find_box_region("Obstacle").has_value());
    }
}

TEST_CASE("the solver can take a configuration from memory")
{
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(sample_configuration());

    CHECK(solver.get_project_name() == "sample");
    CHECK(solver.get_box_regions().size() == 3);
    REQUIRE(solver.has_domain());
    CHECK(solver.get_domain().get_name() == "tank");
}

TEST_CASE("the top-level keys have one fixed order: the order of the project tree")
{
    // Project, Global Settings, Regions, Geometries, Materials, Particle Groups, Sources, Domain,
    // Solver, Particles in the tree
    CHECK(ParticlesPlaygroundConfiguration::top_level_keys() ==
          std::vector<std::string>{"project_name", "global_settings", "box_regions", "geometries",
                                   "materials", "particle_groups", "sources", "domain", "solver",
                                   "particles"});

    // A file with every option, written by hand in another order, is saved in the fixed order
    const fs::path folder = scratch_folder("fixed_order");
    const fs::path path = folder / "configuration.json";
    {
        std::ofstream out(path);
        out << R"({
            "particles": { "visualization_settings": { "opacity": 0.5 } },
            "solver": { "simulation_time": 2.0 },
            "global_settings": { "kernel_type": "quintic" },
            "geometries": [ { "name": "box", "file": "open_box.stl" } ],
            "sources": { "volumetric_sources": [ { "name": "s", "particle_group": "g",
                                                  "box_region": "tank" } ] },
            "domain": { "box_region": "tank" },
            "particle_groups": [ { "name": "g", "size": 0.01, "kernel_factor": 1.3,
                                   "material": "w" } ],
            "materials": { "fluid_materials": [ { "name": "w", "density": 1000,
                                                  "viscosity": 0.001 } ] },
            "box_regions": [ { "name": "tank", "center": { "x": 0, "y": 0, "z": 0 },
                               "dimensions": { "x": 1, "y": 1, "z": 1 } } ],
            "project_name": "any order"
        })";
    }
    ParticlesPlaygroundConfiguration::read_file(path).write_file(path);

    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(read_text(path));
    std::vector<std::string> keys;
    for (const auto &item : written.items())
    {
        keys.push_back(item.key());
    }
    CHECK(keys == ParticlesPlaygroundConfiguration::top_level_keys());
}
