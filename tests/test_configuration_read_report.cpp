#include <configuration/configuration_read_report.h>
#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_configuration_read_report/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace
{
fs::path data(const std::string &name)
{
    return fs::path(PPG_TEST_DATA_DIR) / name;
}

// Reads a file of this test; the report is returned also when reading fails.
ConfigurationReadReport report_of(const std::string &name)
{
    ConfigurationReadReport report;
    try
    {
        (void)ParticlesPlaygroundConfiguration::read_file(data(name), report);
    }
    catch (const std::exception &error)
    {
        // a failed reading is always visible in the report
        CHECK(!succeeded(report));
        CHECK(report.error == error.what());
    }
    return report;
}

const ReportLine *find_key(const ConfigurationReadReport &report, const std::string &key)
{
    for (const ReportLine &line : report.keys)
    {
        if (line.key == key)
        {
            return &line;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE("the report of a complete file lists every key of every item, in tree order")
{
    const ConfigurationReadReport report = report_of("complete.json");
    REQUIRE(succeeded(report));
    CHECK(report.file == data("complete.json").string());
    CHECK(report.added_defaults.empty());

    // project_name, global_settings with its 3 keys, box_regions with 3 boxes, a geometry,
    // materials (one fluid, one solid), a particle group, sources with 2 sources, domain with its
    // keys, solver with its 2 keys, particles with its visualization settings
    std::vector<std::string> keys;
    std::vector<int> depths;
    for (const ReportLine &line : report.keys)
    {
        keys.push_back(line.key);
        depths.push_back(line.depth);
        CHECK(line.status == KeyStatus::found);
    }
    CHECK(keys == std::vector<std::string>{"project_name",
                                           "global_settings",
                                           "gravity",
                                           "maximum_expected_velocity",
                                           "kernel_type",
                                           "box_regions",
                                           "[0] tank",
                                           "[1] water column",
                                           "[2] obstacle",
                                           "geometries",
                                           "[0] open box",
                                           "file",
                                           "maximum_edge_size",
                                           "materials",
                                           "fluid_materials",
                                           "[0] water",
                                           "density",
                                           "viscosity",
                                           "solid_materials",
                                           "[0] steel",
                                           "density",
                                           "particle_groups",
                                           "[0] water particles",
                                           "size",
                                           "kernel_factor",
                                           "material",
                                           "sources",
                                           "volumetric_sources",
                                           "[0] water",
                                           "particle_group",
                                           "box_region",
                                           "seed_point",
                                           "[1] jet",
                                           "particle_group",
                                           "box_region",
                                           "seed_point",
                                           "domain",
                                           "box_region",
                                           "visualization_settings",
                                           "ruler_divisions",
                                           "solver",
                                           "simulation_time",
                                           "output_interval",
                                           "run_mode",
                                           "particles",
                                           "visualization_settings",
                                           "opacity",
                                           "color_by",
                                           "color_component"});
    CHECK(depths == std::vector<int>{0, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 2, 2, 0, 1, 2, 3,
                                     3, 1, 2, 3, 0, 1, 2, 2, 2, 0, 1, 2, 3, 3, 3, 2, 3,
                                     3, 3, 0, 1, 1, 2, 0, 1, 1, 1, 0, 1, 2, 2, 2});

    // the top-level keys come in the fixed order, the order of the project tree
    std::vector<std::string> top_level;
    for (const ReportLine &line : report.keys)
    {
        if (line.depth == 0)
        {
            top_level.push_back(line.key);
        }
    }
    CHECK(top_level == ParticlesPlaygroundConfiguration::top_level_keys());

    CHECK(find_key(report, "project_name")->detail == "\"dam_break_3d\"");
    CHECK(find_key(report, "gravity")->detail == "(0, -9.81, 0) m/s2");
    CHECK(find_key(report, "maximum_expected_velocity")->detail == "1 m/s");
    CHECK(find_key(report, "kernel_type")->detail == "\"wendland\"");
    CHECK(find_key(report, "box_regions")->detail == "3 box regions");
    CHECK(find_key(report, "[0] tank")->detail ==
          "lower_limit (-0.02, -0.02, -0.02), upper_limit (1.62, 0.82, 0.42)");
    CHECK(find_key(report, "[2] obstacle")->detail ==
          "center (1, 0.1, 0.2), dimensions (0.1, 0.2, 0.1)");
    CHECK(find_key(report, "ruler_divisions")->detail == "10");
    CHECK(find_key(report, "geometries")->detail == "1 geometry");
    CHECK(find_key(report, "maximum_edge_size")->detail == "0.5 m");
    CHECK(find_key(report, "file")->detail == "\"open_box.stl\"");
    CHECK(find_key(report, "volumetric_sources")->detail == "2 volumetric sources");
    CHECK(report.keys.at(16).detail == "1000 kg/m3");
    CHECK(report.keys.at(17).detail == "0.001 Pa s");
    CHECK(report.keys.at(20).detail == "7850 kg/m3");
    CHECK(report.keys.at(23).detail == "0.01 m");
    CHECK(report.keys.at(24).detail == "1.3 (smoothing length 0.013 m)");
    CHECK(report.keys.at(25).detail == "\"water\" (fluid)");
    CHECK(report.keys.at(29).detail == "\"water particles\"");
    CHECK(report.keys.at(30).detail == "\"water column\"");
    CHECK(report.keys.at(31).detail == "center of the box region (0.2, 0.3, 0.2)");
    CHECK(report.keys.at(33).detail == "\"water particles\"");
    CHECK(report.keys.at(34).detail == "\"tank\"");
    CHECK(report.keys.at(35).detail == "custom point (1.2, 0.4, 0.2)");
    CHECK(report.keys.at(37).detail == "\"tank\""); // the box region of the domain
    CHECK(find_key(report, "simulation_time")->detail == "2.5 s");
    CHECK(find_key(report, "output_interval")->detail == "0.05 s");
    CHECK(find_key(report, "run_mode")->detail == "\"gpu\"");
    CHECK(find_key(report, "opacity")->detail == "1");
    CHECK(find_key(report, "color_by")->detail == "\"none\" (one solid color)");
    CHECK(find_key(report, "color_component")->detail == "\"magnitude\" (not used)");
}

TEST_CASE("missing visualization settings are reported as added, with their default value")
{
    const ConfigurationReadReport report = report_of("missing_visualization_settings.json");
    REQUIRE(succeeded(report));

    const ReportLine *settings = find_key(report, "visualization_settings");
    REQUIRE(settings != nullptr);
    CHECK(settings->status == KeyStatus::added);
    const ReportLine *divisions = find_key(report, "ruler_divisions");
    REQUIRE(divisions != nullptr);
    CHECK(divisions->status == KeyStatus::added);
    CHECK(divisions->detail == "10 (default)");
    CHECK(report.added_defaults ==
          std::vector<std::string>{"domain > visualization_settings > ruler_divisions = 10"});
}

TEST_CASE("optional keys that are not in the file are reported as absent")
{
    const ConfigurationReadReport report = report_of("only_project_name.json");
    REQUIRE(succeeded(report));
    REQUIRE(report.keys.size() == 10);
    CHECK(report.keys.at(1).key == "global_settings");
    CHECK(report.keys.at(1).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(1).detail == "default values: gravity (0, -9.81, 0) m/s2, "
                                      "maximum_expected_velocity 1 m/s, kernel_type \"wendland\"");
    CHECK(report.keys.at(2).key == "box_regions");
    CHECK(report.keys.at(2).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(3).key == "geometries");
    CHECK(report.keys.at(3).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(4).key == "materials");
    CHECK(report.keys.at(4).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(5).key == "particle_groups");
    CHECK(report.keys.at(5).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(6).key == "sources");
    CHECK(report.keys.at(6).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(7).key == "domain");
    CHECK(report.keys.at(7).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(8).key == "solver");
    CHECK(report.keys.at(8).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(8).detail ==
          "default values: simulation_time 1 s, output_interval 0.01 s, run_mode \"gpu\"");
    CHECK(report.keys.at(9).key == "particles");
    CHECK(report.keys.at(9).status == KeyStatus::not_in_file);
    CHECK(report.keys.at(9).detail == "default values: visualization_settings > opacity 1, "
                                      "color_by \"none\", color_component \"magnitude\"");
}

TEST_CASE("the report stops at the key that is wrong, and says why")
{
    SECTION("a box with a size of 0: the boxes before it are reported, then the error")
    {
        const ConfigurationReadReport report = report_of("bad_second_box.json");
        CHECK(report.file_read);
        CHECK(!succeeded(report));
        REQUIRE(report.keys.size() == 5); // project_name, global_settings, box_regions, two boxes
        CHECK(report.keys.at(3).key == "[0] good");
        CHECK(report.keys.at(3).status == KeyStatus::found);
        CHECK(report.keys.at(4).key == "[1] flat");
        CHECK(report.keys.at(4).status == KeyStatus::error);
        CHECK_THAT(report.error, ContainsSubstring("box_regions[1]"));
    }
    SECTION("no project_name")
    {
        const ConfigurationReadReport report = report_of("no_project_name.json");
        REQUIRE(report.keys.size() == 1);
        CHECK(report.keys.at(0).status == KeyStatus::error);
        CHECK(report.error == "\"project_name\" is missing: every configuration file needs one");
    }
    SECTION("not valid json: step 1 fails")
    {
        const ConfigurationReadReport report = report_of("not_json.json");
        CHECK(!report.file_read);
        CHECK(report.keys.empty());
        CHECK_THAT(report.error, ContainsSubstring("parse error"));
    }
    SECTION("a file that does not exist: step 1 fails")
    {
        const ConfigurationReadReport report = report_of("does_not_exist.json");
        CHECK(!report.file_read);
        CHECK_THAT(report.error, ContainsSubstring("Could not open configuration file"));
    }
}

TEST_CASE("the formatted report has the three steps and aligned columns")
{
    const std::string text = format_read_report(report_of("missing_visualization_settings.json"));

    CHECK_THAT(text, ContainsSubstring("  Step 1  Read the file ...."));
    CHECK_THAT(text, ContainsSubstring(" ok\n"));
    CHECK_THAT(text, ContainsSubstring("  Step 2  Check the keys"));
    CHECK_THAT(text, ContainsSubstring("  Step 3  Result"));
    CHECK_THAT(text, ContainsSubstring("ADDED"));
    CHECK_THAT(text, ContainsSubstring("- domain > visualization_settings > ruler_divisions = 10"));
    CHECK_THAT(text, ContainsSubstring("save to write them"));

    // the status column starts at the same place on every key line
    std::size_t status_column = std::string::npos;
    std::size_t start = 0;
    while (start < text.size())
    {
        const std::size_t end = text.find('\n', start);
        const std::string line = text.substr(start, end - start);
        for (const char *status : {"found", "ADDED"})
        {
            const std::size_t at = line.find(std::string(status));
            if (at != std::string::npos && line.find("Step") == std::string::npos)
            {
                if (status_column == std::string::npos)
                {
                    status_column = at;
                }
                CHECK(at == status_column);
            }
        }
        start = end + 1;
    }
    CHECK(status_column != std::string::npos);
}

TEST_CASE("the formatted report of a failed reading says the file was not opened")
{
    const std::string not_json = format_read_report(report_of("not_json.json"));
    CHECK_THAT(not_json, ContainsSubstring("Read the file"));
    CHECK_THAT(not_json, ContainsSubstring("FAILED"));
    CHECK_THAT(not_json, ContainsSubstring("The file was not opened"));

    const std::string bad_box = format_read_report(report_of("bad_second_box.json"));
    CHECK_THAT(bad_box, ContainsSubstring("ERROR"));
    CHECK_THAT(bad_box, ContainsSubstring("Not opened: box_regions[1]"));
}
