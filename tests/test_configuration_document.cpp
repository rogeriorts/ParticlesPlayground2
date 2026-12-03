#include <filesystem>
#include <gui/configuration_document.h>
#include <stdexcept>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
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

TEST_CASE("changing a global setting is an edit; the same value is not")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    document.set_gravity(document.get_configuration().get_gravity());
    CHECK(!document.is_modified());

    Real3 gravity = document.get_configuration().get_gravity();
    gravity.x = 2.0;
    document.set_gravity(gravity);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_gravity().x == Catch::Approx(2.0));
}

TEST_CASE("the maximum expected velocity and the kernel type are edits; a bad velocity is refused")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    document.set_maximum_expected_velocity(
        document.get_configuration().get_maximum_expected_velocity());
    document.set_kernel_type(document.get_configuration().get_kernel_type());
    CHECK(!document.is_modified());

    CHECK_THROWS(document.set_maximum_expected_velocity(0));
    CHECK(!document.is_modified());

    document.set_maximum_expected_velocity(4.0);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_maximum_expected_velocity() == Catch::Approx(4.0));
    document.set_kernel_type(KernelType::quintic);
    CHECK(document.get_configuration().get_kernel_type() == KernelType::quintic);
}

TEST_CASE("the simulation time and the output interval are edits; bad values are refused")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    document.set_simulation_time(document.get_configuration().get_simulation_time());
    document.set_output_interval(document.get_configuration().get_output_interval());
    CHECK(!document.is_modified());

    CHECK_THROWS(document.set_simulation_time(0));
    CHECK_THROWS(document.set_output_interval(-0.01));
    CHECK(!document.is_modified());

    document.set_simulation_time(3.0);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_simulation_time() == Catch::Approx(3.0));
    document.set_output_interval(0.1);
    CHECK(document.get_configuration().get_output_interval() == Catch::Approx(0.1));
}

TEST_CASE("the run mode is an edit")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.set_run_mode(document.get_configuration().get_run_mode());
    CHECK(!document.is_modified());
    document.set_run_mode(RunMode::cpu);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_run_mode() == RunMode::cpu);
}

TEST_CASE("the opacity of the particles is an edit; a bad opacity is refused")
{
    ConfigurationDocument document;
    document.open(dam_break_file());

    document.set_particles_opacity(document.get_configuration().get_particles_opacity());
    CHECK(!document.is_modified());
    CHECK_THROWS(document.set_particles_opacity(2.0));
    CHECK(!document.is_modified());

    document.set_particles_opacity(0.25);
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_particles_opacity() == Catch::Approx(0.25));
}

TEST_CASE("the coloring of the particles is an edit")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.set_particles_coloring(document.get_configuration().get_particles_coloring());
    CHECK(!document.is_modified());
    // the same coloring written another way (a component for a scalar) is no change either
    document.set_particles_coloring(ParticleColoring{std::nullopt, ColorComponent::x});
    CHECK(!document.is_modified());

    document.set_particles_coloring(
        ParticleColoring{Quantity::particle_positions, ColorComponent::x});
    CHECK(document.is_modified());
    CHECK(document.get_configuration().get_particles_coloring().component == ColorComponent::x);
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

// --- several items at once ------------------------------------------------------------------

TEST_CASE("one coordinate set in several boxes: each keeps its other values and its form")
{
    ConfigurationDocument document;
    document.open(dam_break_file()); // tank, water column (limits), obstacle (center)
    const auto &boxes = document.get_configuration().get_box_regions();

    // dimension y = 0.5 for the water column and the obstacle
    document.set_box_vector_component({1, 2}, BoxVector::dimensions, 1, 0.5);
    CHECK(document.is_modified());

    const PlaygroundSmartBoxDefinition &water = boxes.at(1);
    CHECK(water.get_definition_mode() == BoxDefinitionMode::lower_and_upper_limits);
    CHECK(water.get_box_dimensions().y == Catch::Approx(0.5));
    CHECK(water.get_box_center().y == Catch::Approx(0.3)); // its center did not move
    CHECK(water.get_box_dimensions().x == Catch::Approx(0.4));

    const PlaygroundSmartBoxDefinition &obstacle = boxes.at(2);
    CHECK(obstacle.get_definition_mode() == BoxDefinitionMode::center_and_dimensions);
    CHECK(obstacle.get_box_dimensions().y == Catch::Approx(0.5));
    CHECK(obstacle.get_box_center().x == Catch::Approx(1.0));

    CHECK(boxes.at(0).get_box_upper_bounds().y == Catch::Approx(0.82)); // tank untouched
}

TEST_CASE("an edit of several boxes is all or nothing")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    const auto &boxes = document.get_configuration().get_box_regions();

    SECTION("a value they all have already is not a change")
    {
        document.set_box_vector_component({1, 2}, BoxVector::lower_limit, 1, 0.0);
        CHECK(!document.is_modified());
    }
    SECTION("a value that breaks a rule in one box changes none")
    {
        // upper limit x = 0.5: fine for the water column (0 to 0.4), not for the obstacle
        // (0.95 to 1.05)
        CHECK_THROWS(document.set_box_vector_component({1, 2}, BoxVector::upper_limit, 0, 0.5));
        CHECK(!document.is_modified());
        CHECK(boxes.at(1).get_box_upper_bounds().x == Catch::Approx(0.4));
    }
    SECTION("the form of several boxes at once; they do not move")
    {
        document.set_box_definition_mode({1, 2}, BoxDefinitionMode::center_and_dimensions);
        CHECK(boxes.at(1).get_definition_mode() == BoxDefinitionMode::center_and_dimensions);
        CHECK(boxes.at(2).get_definition_mode() == BoxDefinitionMode::center_and_dimensions);
        CHECK(boxes.at(1).get_box_upper_bounds().y == Catch::Approx(0.6));
    }
}

TEST_CASE("several volumetric sources edited at once")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.add_volumetric_source(); // in the water column (0 to 0.4, 0 to 0.6, 0 to 0.4)
    document.add_volumetric_source();
    const auto &configuration = document.get_configuration();

    SECTION("to custom: each starts from its center; then one coordinate for both")
    {
        document.set_sources_seed_point_mode({0, 1}, SeedPointMode::custom);
        CHECK(configuration.get_volumetric_sources().at(0).get_seed_point_mode() ==
              SeedPointMode::custom);
        CHECK(configuration.get_seed_point(1).y == Catch::Approx(0.3));

        document.set_sources_seed_point_component({0, 1}, 0, 0.1);
        CHECK(configuration.get_seed_point(0).x == Catch::Approx(0.1));
        CHECK(configuration.get_seed_point(1).x == Catch::Approx(0.1));
        CHECK(configuration.get_seed_point(1).y == Catch::Approx(0.3));
    }
    SECTION("another box for both; refused if a custom point would be outside it")
    {
        document.set_sources_box_region({0, 1}, "tank");
        CHECK(configuration.get_volumetric_sources().at(1).get_box_region() == "tank");

        document.set_sources_seed_point_component({1}, 0, 1.5); // inside the tank only
        CHECK_THROWS(document.set_sources_box_region({0, 1}, "water column"));
        CHECK(configuration.get_volumetric_sources().at(0).get_box_region() == "tank");
    }
}

TEST_CASE("several items deleted at once")
{
    ConfigurationDocument document;
    document.open(dam_break_file());
    document.add_volumetric_source(); // uses the water column (box 1)

    SECTION("a box together with the source that uses it")
    {
        document.remove_items({1, 2}, {0});
        CHECK(document.get_configuration().get_box_regions().size() == 1);
        CHECK(document.get_configuration().get_volumetric_sources().empty());
    }
    SECTION("a box still used by a source that stays: nothing is deleted")
    {
        document.save_as(fs::temp_directory_path() / "ppg2_document_delete.json");
        CHECK_THROWS(document.remove_items({1, 2}, {}));
        CHECK(document.get_configuration().get_box_regions().size() == 3);
        CHECK(!document.is_modified());
    }
}

TEST_CASE("an arrow on a field that shows (several) moves each item from its own value")
{
    ConfigurationDocument document;
    document.open(dam_break_file()); // tank, water column (lower x 0), obstacle (center x 1)
    const auto &configuration = document.get_configuration();

    // centre x + 0.1 for all three boxes: each one moves by 0.1, none jumps to one value
    const std::vector<double> before{
        configuration.get_box_regions().at(0).get_box_center().x,
        configuration.get_box_regions().at(1).get_box_center().x,
        configuration.get_box_regions().at(2).get_box_center().x,
    };
    document.shift_box_vector_component({0, 1, 2}, BoxVector::center, 0, 0.1);
    for (std::size_t i = 0; i < 3; ++i)
    {
        CHECK(configuration.get_box_regions().at(i).get_box_center().x ==
              Catch::Approx(before.at(i) + 0.1));
    }

    // the same for the seed points of two sources
    document.add_volumetric_source();
    document.add_volumetric_source();
    document.set_sources_seed_point_mode({0, 1}, SeedPointMode::custom);
    document.set_sources_seed_point_component({1}, 1, 0.5);
    document.shift_sources_seed_point_component({0, 1}, 1, -0.1);
    CHECK(configuration.get_seed_point(0).y == Catch::Approx(0.2));
    CHECK(configuration.get_seed_point(1).y == Catch::Approx(0.4));
}

// --- materials ------------------------------------------------------------------------------

TEST_CASE("new materials get a free name and default values of their type")
{
    ConfigurationDocument document;
    CHECK(document.add_material(MaterialType::fluid) == 0);
    CHECK(document.add_material(MaterialType::fluid) == 1);
    CHECK(document.add_material(MaterialType::solid) == 0);
    const auto &fluids = document.get_configuration().get_materials(MaterialType::fluid);
    const auto &solids = document.get_configuration().get_materials(MaterialType::solid);
    CHECK(fluids.at(0).get_name() == "fluid");
    CHECK(fluids.at(1).get_name() == "fluid 2");
    CHECK(fluids.at(0).get_density() == 1000.0);
    CHECK(fluids.at(0).get_viscosity() == 0.001);
    CHECK(solids.at(0).get_name() == "solid");
    CHECK(solids.at(0).get_density() == 2500.0);
    CHECK(document.is_modified());
}

TEST_CASE("several materials of one type edited at once, all or nothing")
{
    ConfigurationDocument document;
    document.add_material(MaterialType::fluid);
    document.add_material(MaterialType::fluid);
    const auto &fluids = document.get_configuration().get_materials(MaterialType::fluid);

    document.set_materials_property(MaterialType::fluid, {0, 1}, MaterialProperty::density, 998.0);
    CHECK(fluids.at(0).get_density() == 998.0);
    CHECK(fluids.at(1).get_density() == 998.0);

    // a solid has no viscosity
    document.add_material(MaterialType::solid);
    CHECK_THROWS_AS(
        document.set_materials_property(MaterialType::solid, {0}, MaterialProperty::viscosity, 0.5),
        std::logic_error);

    // out of range in all: nothing changes
    CHECK_THROWS(document.set_materials_property(MaterialType::fluid, {0, 1},
                                                 MaterialProperty::viscosity, -1.0));
    CHECK(fluids.at(1).get_viscosity() == 0.001);
}

TEST_CASE("materials are deleted with the other selected items")
{
    ConfigurationDocument document;
    document.add_material(MaterialType::fluid);
    document.add_material(MaterialType::solid);
    document.add_material(MaterialType::solid);
    document.remove_items({}, {}, {0}, {1});
    CHECK(document.get_configuration().get_materials(MaterialType::fluid).empty());
    CHECK(document.get_configuration().get_materials(MaterialType::solid).size() == 1);
    CHECK(document.get_configuration().get_materials(MaterialType::solid).at(0).get_name() ==
          "solid");
}

// --- particle groups -------------------------------------------------------------------------

TEST_CASE("a new particle group needs a material and gets default values")
{
    ConfigurationDocument document;
    CHECK_THROWS_WITH(document.add_particle_group(),
                      Catch::Matchers::ContainsSubstring("needs a material"));

    document.add_material(MaterialType::solid);
    document.add_material(MaterialType::fluid);
    CHECK(document.add_particle_group() == 0);
    CHECK(document.add_particle_group() == 1);
    const auto &groups = document.get_configuration().get_particle_groups();
    CHECK(groups.at(0).get_name() == "particle group");
    CHECK(groups.at(1).get_name() == "particle group 2");
    CHECK(groups.at(0).get_size() == 0.01);
    CHECK(groups.at(0).get_kernel_factor() == 1.3);
    CHECK(groups.at(0).get_material() == "fluid"); // the fluids come first
}

TEST_CASE("several particle groups edited at once, all or nothing")
{
    ConfigurationDocument document;
    document.add_material(MaterialType::fluid);
    document.add_material(MaterialType::solid);
    document.add_particle_group();
    document.add_particle_group();
    const auto &groups = document.get_configuration().get_particle_groups();

    document.set_particle_groups_property({0, 1}, ParticleGroupProperty::size, 0.005);
    CHECK(groups.at(0).get_size() == 0.005);
    CHECK(groups.at(1).get_size() == 0.005);

    CHECK_THROWS(
        document.set_particle_groups_property({0, 1}, ParticleGroupProperty::kernel_factor, 0.0));
    CHECK(groups.at(1).get_kernel_factor() == 1.3);

    document.set_particle_groups_material({0, 1}, "solid");
    CHECK(groups.at(0).get_material() == "solid");
    CHECK_THROWS(document.set_particle_groups_material({0, 1}, "nothing"));
    CHECK(groups.at(1).get_material() == "solid");

    // a group and its material deleted together
    document.remove_items({}, {}, {}, {0}, {0, 1});
    CHECK(groups.empty());
    CHECK(document.get_configuration().get_materials(MaterialType::solid).empty());
}

TEST_CASE("a new volumetric source needs a particle group, and several get one at once")
{
    ConfigurationDocument document;
    document.add_box();
    CHECK_THROWS_WITH(document.add_volumetric_source(),
                      Catch::Matchers::ContainsSubstring("needs a particle group"));

    document.open(dam_break_file()); // one material and the group "water particles"
    document.add_volumetric_source();
    document.add_volumetric_source();
    const auto &sources = document.get_configuration().get_volumetric_sources();
    CHECK(sources.at(0).get_particle_group() == "water particles");

    const std::size_t second = document.add_particle_group();
    const std::string other =
        document.get_configuration().get_particle_groups().at(second).get_name();
    document.set_sources_particle_group({0, 1}, other);
    CHECK(sources.at(0).get_particle_group() == other);
    CHECK(sources.at(1).get_particle_group() == other);
    CHECK_THROWS(document.set_sources_particle_group({0, 1}, "nothing"));
    CHECK(sources.at(1).get_particle_group() == other);

    // a group deleted together with the sources that use it
    document.remove_items({}, {0, 1}, {}, {}, {second});
    CHECK(sources.empty());
}
