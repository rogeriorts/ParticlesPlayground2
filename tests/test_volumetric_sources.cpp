#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_volumetric_sources/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;

namespace
{
fs::path data(const std::string &name)
{
    return fs::path(PPG_TEST_DATA_DIR) / name;
}

bool same(const Real3 &a, const Real3 &b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

// The file of this test, changed by `change`, written to a temporary file and read back.
template <typename Change>
ParticlesPlaygroundConfiguration read_changed(const std::string &test_name, Change change)
{
    std::ifstream in(data("sources.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path = fs::temp_directory_path() / ("ppg2_sources_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}

json &first_source(json &configuration)
{
    return configuration["sources"]["volumetric_sources"][0];
}

// tank (0 to 2 along x, 0 to 1 along y and z), water column (0 to 0.4 along each axis)
PlaygroundSmartBoxDefinition limits_box(const std::string &name, Real3 lower, Real3 upper)
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(name);
    box.set_box_bounds(lower, upper);
    return box;
}

ParticlesPlaygroundConfiguration two_boxes()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("sources");
    configuration.add_box_region(limits_box("tank", {0, 0, 0}, {2, 1, 1}));
    configuration.add_box_region(limits_box("water column", {0, 0, 0}, {0.4, 0.4, 0.4}));
    MaterialDefinition water(MaterialType::fluid);
    water.set_name("water");
    configuration.add_material(water);
    ParticleGroupDefinition particles;
    particles.set_name("particles");
    particles.set_material("water");
    configuration.add_particle_group(particles);
    return configuration;
}

VolumetricSource source_in(const std::string &name, const std::string &box)
{
    VolumetricSource source;
    source.set_name(name);
    source.set_box_region(box);
    source.set_particle_group("particles");
    return source;
}
} // namespace

TEST_CASE("volumetric sources are read with their box region and seed point")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("sources.json"));
    const auto &sources = configuration.get_volumetric_sources();
    REQUIRE(sources.size() == 3);

    CHECK(sources.at(0).get_name() == "water");
    CHECK(sources.at(0).get_box_region() == "water column");
    CHECK(sources.at(0).get_seed_point_mode() == SeedPointMode::center);
    CHECK(same(configuration.get_seed_point(0), {0.2, 0.2, 0.2}));

    CHECK(sources.at(1).get_name() == "jet");
    CHECK(sources.at(1).get_seed_point_mode() == SeedPointMode::custom);
    CHECK(same(configuration.get_seed_point(1), {1.5, 0.5, 0.5}));

    // "seed_point" left out: the center
    CHECK(sources.at(2).get_seed_point_mode() == SeedPointMode::center);
    CHECK(same(configuration.get_seed_point(2), {1, 0.5, 0.5}));
}

TEST_CASE("volumetric sources are written back the same way")
{
    const auto read = ParticlesPlaygroundConfiguration::read_file(data("sources.json"));
    const fs::path path = fs::temp_directory_path() / "ppg2_sources_written.json";
    read.write_file(path);

    std::ifstream in(path);
    const json written = json::parse(in);
    const json &list = written.at("sources").at("volumetric_sources");
    REQUIRE(list.size() == 3);
    CHECK(list.at(0).at("seed_point") == "center");
    CHECK(list.at(1).at("seed_point").at("x") == 1.5);
    CHECK(list.at(2).at("seed_point") == "center"); // the default is written
    CHECK(list.at(1).at("box_region") == "tank");

    const auto again = ParticlesPlaygroundConfiguration::read_file(path);
    CHECK(again.get_volumetric_sources().size() == 3);
    CHECK(same(again.get_seed_point(1), {1.5, 0.5, 0.5}));
}

TEST_CASE("a configuration without sources does not write the sources key")
{
    const fs::path path = fs::temp_directory_path() / "ppg2_sources_none.json";
    two_boxes().write_file(path);
    std::ifstream in(path);
    CHECK(!json::parse(in).contains("sources"));
}

TEST_CASE("wrong volumetric sources are refused, and the message says where")
{
    SECTION("unknown box region")
    {
        CHECK_THROWS_WITH(
            read_changed("unknown_box", [](json &c) { first_source(c)["box_region"] = "nope"; }),
            ContainsSubstring("sources > volumetric_sources[0]") &&
                ContainsSubstring("no box named \"nope\""));
    }
    SECTION("custom seed point outside its box region")
    {
        CHECK_THROWS_WITH(
            read_changed("outside", [](json &c)
                         { first_source(c)["seed_point"] = {{"x", 1.0}, {"y", 0.1}, {"z", 0.1}}; }),
            ContainsSubstring("is outside its box region \"water column\""));
    }
    SECTION("two sources with the same name")
    {
        CHECK_THROWS_WITH(
            read_changed("same_name",
                         [](json &c) { c["sources"]["volumetric_sources"][1]["name"] = "water"; }),
            ContainsSubstring("volumetric_sources[1]") &&
                ContainsSubstring("already used by volumetric_sources[0]"));
    }
    SECTION("no name, an empty name, no box region")
    {
        CHECK_THROWS_WITH(read_changed("no_name", [](json &c) { first_source(c).erase("name"); }),
                          ContainsSubstring("the source has no \"name\""));
        CHECK_THROWS_WITH(read_changed("empty_name", [](json &c) { first_source(c)["name"] = ""; }),
                          ContainsSubstring("\"name\" must not be empty"));
        CHECK_THROWS_WITH(
            read_changed("no_box", [](json &c) { first_source(c).erase("box_region"); }),
            ContainsSubstring("\"box_region\" is missing"));
    }
    SECTION("a seed point that is neither \"center\" nor a point")
    {
        CHECK_THROWS_WITH(
            read_changed("bad_seed", [](json &c) { first_source(c)["seed_point"] = "middle"; }),
            ContainsSubstring("\"seed_point\" must be \"center\" or a point"));
    }
    SECTION("sources and volumetric_sources written the wrong way")
    {
        CHECK_THROWS_WITH(
            read_changed("sources_list", [](json &c) { c["sources"] = json::array(); }),
            ContainsSubstring("sources: must be written as"));
        CHECK_THROWS_WITH(
            read_changed("not_a_list", [](json &c) { c["sources"]["volumetric_sources"] = 3; }),
            ContainsSubstring("\"volumetric_sources\" must be a list"));
    }
}

TEST_CASE("editing the boxes keeps the volumetric sources valid")
{
    ParticlesPlaygroundConfiguration configuration = two_boxes();
    VolumetricSource jet = source_in("jet", "tank");
    jet.set_custom_seed_point({1.5, 0.5, 0.5});
    configuration.add_volumetric_source(jet);
    configuration.add_volumetric_source(source_in("water", "water column"));

    SECTION("renaming a box: its sources follow the new name")
    {
        configuration.replace_box_region(0, limits_box("big tank", {0, 0, 0}, {2, 1, 1}));
        CHECK(configuration.get_volumetric_sources().at(0).get_box_region() == "big tank");
    }
    SECTION("moving a box away from a custom seed point is refused")
    {
        CHECK_THROWS_WITH(
            configuration.replace_box_region(0, limits_box("tank", {0, 0, 0}, {1, 1, 1})),
            ContainsSubstring("seed point of the volumetric source \"jet\" would be outside"));
        CHECK(configuration.get_box_regions().at(0).get_box_upper_bounds().x == 2);
    }
    SECTION("a seed point at the center follows its box")
    {
        configuration.replace_box_region(1, limits_box("water column", {1, 0, 0}, {2, 1, 1}));
        CHECK(same(configuration.get_seed_point(1), {1.5, 0.5, 0.5}));
    }
    SECTION("a box used by a source cannot be deleted")
    {
        CHECK_THROWS_WITH(configuration.remove_box_region(1),
                          ContainsSubstring("is used by the volumetric source \"water\""));
        CHECK(configuration.get_box_regions().size() == 2);
        configuration.remove_volumetric_source(1);
        configuration.remove_box_region(1); // not used anymore
        CHECK(configuration.get_box_regions().size() == 1);
    }
    SECTION("a source moved outside its box, or renamed like another one, is refused")
    {
        VolumetricSource outside = configuration.get_volumetric_sources().at(1);
        outside.set_custom_seed_point({1.0, 0.1, 0.1});
        CHECK_THROWS(configuration.replace_volumetric_source(1, outside));

        VolumetricSource clash = configuration.get_volumetric_sources().at(1);
        clash.set_name("jet");
        CHECK_THROWS(configuration.replace_volumetric_source(1, clash));
        CHECK(configuration.get_volumetric_sources().at(1).get_name() == "water");
    }
    SECTION("a bad index is std::out_of_range")
    {
        CHECK_THROWS_AS(configuration.remove_volumetric_source(5), std::out_of_range);
        CHECK_THROWS_AS(configuration.replace_volumetric_source(5, jet), std::out_of_range);
    }
}

TEST_CASE("a seed point on a face of its box is inside")
{
    ParticlesPlaygroundConfiguration configuration = two_boxes();
    VolumetricSource corner = source_in("corner", "tank");
    corner.set_custom_seed_point({2, 1, 1});
    CHECK_NOTHROW(configuration.add_volumetric_source(corner));
}

TEST_CASE("a volumetric source has the particle group of its particles")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("sources.json"));
    CHECK(configuration.get_volumetric_sources().at(0).get_particle_group() == "water particles");

    SECTION("it is required, and must name a particle group")
    {
        CHECK_THROWS_WITH(
            read_changed("no_group", [](json &c) { first_source(c).erase("particle_group"); }),
            ContainsSubstring("sources > volumetric_sources[0]") &&
                ContainsSubstring("\"particle_group\" is missing"));
        CHECK_THROWS_WITH(
            read_changed("unknown_group", [](json &c) { first_source(c)["particle_group"] = "x"; }),
            ContainsSubstring("no particle group named \"x\""));
        CHECK_THROWS_WITH(
            read_changed("group_not_text", [](json &c) { first_source(c)["particle_group"] = 1; }),
            ContainsSubstring("\"particle_group\" must be the name of a particle group"));
    }
    SECTION("it is written after the name")
    {
        const fs::path path = fs::temp_directory_path() / "ppg2_sources_group_written.json";
        configuration.write_file(path);
        std::ifstream in(path);
        const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
        const auto &source = written.at("sources").at("volumetric_sources").at(0);
        auto key = source.begin();
        ++key;
        CHECK(key.key() == "particle_group");
        CHECK(source.at("particle_group") == "water particles");
    }
}

TEST_CASE("editing the particle groups keeps the volumetric sources valid")
{
    ParticlesPlaygroundConfiguration configuration =
        ParticlesPlaygroundConfiguration::read_file(data("sources.json"));

    SECTION("renaming a group: its sources follow the new name")
    {
        ParticleGroupDefinition group = configuration.get_particle_groups().at(0);
        group.set_name("big particles");
        configuration.replace_particle_group(0, group);
        CHECK(configuration.get_volumetric_sources().at(2).get_particle_group() == "big particles");
    }
    SECTION("a group used by a source cannot be deleted")
    {
        CHECK_THROWS_WITH(configuration.remove_particle_group(0),
                          ContainsSubstring("is used by the volumetric source \"water\""));
        configuration.remove_particle_group(1); // "fine particles": not used
        CHECK(configuration.get_particle_groups().size() == 1);
    }
}
