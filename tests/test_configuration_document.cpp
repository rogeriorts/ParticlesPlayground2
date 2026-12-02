#include <filesystem>
#include <gui/configuration_document.h>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_configuration_document/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;

namespace
{
fs::path scratch_folder(const std::string &test_name)
{
    const fs::path folder = fs::temp_directory_path() / ("ppg2_document_" + test_name);
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

fs::path dam_break_file()
{
    return fs::path(PPG_TEST_DATA_DIR) / "dam_break_3d.json";
}
} // namespace

TEST_CASE("a new document is empty, untitled and not modified")
{
    const ConfigurationDocument document;
    CHECK(!document.has_file());
    CHECK(!document.is_modified());
    CHECK(document.display_name() == "untitled");
    CHECK(document.get_configuration().get_project_name() == "untitled");
    CHECK(document.get_configuration().get_box_regions().empty());
}

TEST_CASE("opening a file loads it, remembers it and is not a modification")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    CHECK(document.has_file());
    CHECK(!document.is_modified());
    CHECK(document.display_name() == "dam_break_3d.json");
    CHECK(document.get_configuration().get_box_regions().size() == 3);
    CHECK(document.get_configuration().get_domain_name() == "tank");
}

TEST_CASE("a file that fails to open leaves the document as it was")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.set_project_name("edited");

    CHECK_THROWS(document.open("does_not_exist.json"));
    CHECK(document.get_configuration().get_project_name() == "edited");
    CHECK(document.is_modified());
    CHECK(document.display_name() == "dam_break_3d.json");
}

TEST_CASE("edits mark the document as modified, saving clears the mark")
{
    const fs::path folder = scratch_folder("save");
    ConfigurationDocument document;

    SECTION("save before having a file is refused, save as works")
    {
        document.set_project_name("my project");
        CHECK(document.is_modified());
        CHECK_THROWS_AS(document.save(), std::logic_error);

        document.save_as(folder / "my_project.json");
        CHECK(!document.is_modified());
        CHECK(document.display_name() == "my_project.json");
        CHECK(ParticlesPlaygroundConfiguration::read_file(folder / "my_project.json")
                  .get_project_name() == "my project");
    }
    SECTION("save writes to the same file")
    {
        document.save_as(folder / "a.json");
        document.add_box();
        CHECK(document.is_modified());
        document.save();
        CHECK(!document.is_modified());
        CHECK(ParticlesPlaygroundConfiguration::read_file(folder / "a.json")
                  .get_box_regions()
                  .size() == 1);
    }
    SECTION("a failed save keeps the file name and the modified mark")
    {
        document.save_as(folder / "a.json");
        document.add_box();
        CHECK_THROWS(document.save_as(folder / "missing_folder" / "b.json"));
        CHECK(document.is_modified());
        CHECK(document.display_name() == "a.json");
    }
    SECTION("setting the same value is not a modification")
    {
        document.set_project_name("untitled");
        document.set_domain_name("");
        CHECK(!document.is_modified());
    }
}

TEST_CASE("new boxes get a free name and a valid size")
{
    ConfigurationDocument document;
    CHECK(document.add_box() == 0);
    CHECK(document.add_box() == 1);
    CHECK(document.add_box() == 2);

    const auto &boxes = document.get_configuration().get_box_regions();
    CHECK(boxes.at(0).get_name() == "box");
    CHECK(boxes.at(1).get_name() == "box 2");
    CHECK(boxes.at(2).get_name() == "box 3");
    CHECK(boxes.at(0).get_is_defined());
    CHECK(boxes.at(0).get_box_dimensions().x == 1.0);
}

TEST_CASE("a duplicated box comes right after the original, with a free name")
{
    ConfigurationDocument document;
    document.open(dam_break_file()); // tank, water column, obstacle

    CHECK(document.duplicate_box(1) == 2);
    CHECK(document.duplicate_box(1) == 2);
    const auto &boxes = document.get_configuration().get_box_regions();
    REQUIRE(boxes.size() == 5);
    CHECK(boxes.at(1).get_name() == "water column");
    CHECK(boxes.at(2).get_name() == "water column copy 2");
    CHECK(boxes.at(3).get_name() == "water column copy");
    CHECK(boxes.at(4).get_name() == "obstacle");
    CHECK(boxes.at(2).get_box_center().x == boxes.at(1).get_box_center().x);
    CHECK(document.get_configuration().get_domain_name() == "tank");
    CHECK(document.is_modified());
}

TEST_CASE("an invalid edit is refused and changes nothing")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    PlaygroundSmartBoxDefinition clash = document.get_configuration().get_box_regions().at(2);
    clash.set_name("tank");
    CHECK_THROWS(document.replace_box(2, clash));
    CHECK_THROWS(document.set_domain_name("nope"));

    CHECK(!document.is_modified());
    CHECK(document.get_configuration().get_box_regions().at(2).get_name() == "obstacle");
    CHECK(document.get_configuration().get_domain_name() == "tank");
}

TEST_CASE("starting a new document forgets the file and the changes")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.add_box();

    document.new_document();
    CHECK(!document.has_file());
    CHECK(!document.is_modified());
    CHECK(document.get_configuration().get_box_regions().empty());
}

TEST_CASE("replacing a box with an identical one is not a modification")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    const PlaygroundSmartBoxDefinition same = document.get_configuration().get_box_regions().at(2);
    document.replace_box(2, same);
    CHECK(!document.is_modified());

    // The same box described the other way is a change: the file will be written differently
    PlaygroundSmartBoxDefinition other_form = same;
    other_form.set_box_bounds(same.get_box_lower_bounds(), same.get_box_upper_bounds());
    document.replace_box(2, other_form);
    CHECK(document.is_modified());
}

TEST_CASE("changing the ruler divisions is an edit; an invalid number is refused")
{
    ConfigurationDocument document;
    document.open(dam_break_file()); // ruler_divisions 10

    document.set_domain_ruler_divisions(10);
    CHECK(!document.is_modified());

    CHECK_THROWS(document.set_domain_ruler_divisions(0));
    CHECK(!document.is_modified());

    document.set_domain_ruler_divisions(5);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_domain_ruler_divisions() == 5);
}

TEST_CASE("opening a file without its visualization settings adds them and marks a change")
{
    ConfigurationDocument document;
    document.open(fs::path(PPG_TEST_DATA_DIR) / "no_visualization_settings.json");

    // not in the file yet: the document is modified, so saving writes them
    CHECK(document.is_modified());
    CHECK(document.get_added_defaults() ==
          std::vector<std::string>{"domain > visualization_settings > ruler_divisions = 10"});
    CHECK(document.get_configuration().get_domain_ruler_divisions() == 10);

    SECTION("a complete file adds nothing and is not modified")
    {
        document.open(dam_break_file());
        CHECK(!document.is_modified());
        CHECK(document.get_added_defaults().empty());
    }
    SECTION("a new document forgets what was added")
    {
        document.new_document();
        CHECK(document.get_added_defaults().empty());
    }
}

TEST_CASE("a new volumetric source gets a free name and a box region that is not the domain")
{
    ConfigurationDocument document;

    SECTION("without box regions it is refused")
    {
        CHECK_THROWS_WITH(document.add_volumetric_source(),
                          Catch::Matchers::ContainsSubstring("needs a box region"));
        CHECK(!document.is_modified());
    }
    SECTION("with box regions")
    {
        document.open(dam_break_file()); // tank (domain), water column, obstacle
        CHECK(document.add_volumetric_source() == 0);
        CHECK(document.add_volumetric_source() == 1);
        const auto &sources = document.get_configuration().get_volumetric_sources();
        CHECK(sources.at(0).get_name() == "source");
        CHECK(sources.at(1).get_name() == "source 2");
        CHECK(sources.at(0).get_box_region() == "water column");
        CHECK(sources.at(0).get_seed_point_mode() == SeedPointMode::center);
        CHECK(document.is_modified());

        // replacing with the same source is not a change
        document.save_as(fs::temp_directory_path() / "ppg2_document_sources.json");
        document.replace_volumetric_source(0, sources.at(0));
        CHECK(!document.is_modified());

        VolumetricSource moved = sources.at(0);
        moved.set_custom_seed_point({0.1, 0.1, 0.1});
        document.replace_volumetric_source(0, moved);
        CHECK(document.is_modified());

        document.remove_volumetric_source(1);
        CHECK(document.get_configuration().get_volumetric_sources().size() == 1);
    }
}
