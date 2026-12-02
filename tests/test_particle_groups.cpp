#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_particle_groups/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;

namespace
{
fs::path data(const std::string &name)
{
    return fs::path(PPG_TEST_DATA_DIR) / name;
}

// The file of this test, changed by `change`, written to a temporary file and read back.
template <typename Change>
ParticlesPlaygroundConfiguration read_changed(const std::string &test_name, Change change)
{
    std::ifstream in(data("groups.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path = fs::temp_directory_path() / ("ppg2_groups_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}

json &first_group(json &configuration)
{
    return configuration["particle_groups"][0];
}
} // namespace

TEST_CASE("particle groups are read with their size, kernel factor and material")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("groups.json"));
    const auto &groups = configuration.get_particle_groups();
    REQUIRE(groups.size() == 2);

    CHECK(groups.at(0).get_name() == "water particles");
    CHECK(groups.at(0).get_size() == 0.01);
    CHECK(groups.at(0).get_kernel_factor() == 1.3);
    CHECK(groups.at(0).get_smoothing_length() == Approx(0.013));
    CHECK(groups.at(0).get_material() == "water");

    CHECK(groups.at(1).get_material() == "steel"); // a solid material is fine too
    CHECK(configuration.find_particle_group("wall particles") == std::optional<std::size_t>{1});
}

TEST_CASE("particle groups are written back exactly")
{
    const auto read = ParticlesPlaygroundConfiguration::read_file(data("groups.json"));
    const fs::path path = fs::temp_directory_path() / "ppg2_groups_written.json";
    read.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    const auto &group = written.at("particle_groups").at(1);
    CHECK(group.begin().key() == "name");
    CHECK(group.at("size") == 0.005);
    CHECK(group.at("kernel_factor") == 1.5);
    CHECK(group.at("material") == "steel");
}

TEST_CASE("wrong particle groups are refused, and the message says where")
{
    SECTION("a material that does not exist")
    {
        CHECK_THROWS_WITH(
            read_changed("unknown", [](json &c) { first_group(c)["material"] = "oil"; }),
            ContainsSubstring("particle_groups[0]") &&
                ContainsSubstring("no material named \"oil\""));
    }
    SECTION("two groups with the same name")
    {
        CHECK_THROWS_WITH(read_changed("same_name", [](json &c)
                                       { c["particle_groups"][1]["name"] = "water particles"; }),
                          ContainsSubstring("particle_groups[1]") &&
                              ContainsSubstring("already used by particle_groups[0]"));
    }
    SECTION("size and kernel factor: present, numbers, greater than 0")
    {
        CHECK_THROWS_WITH(read_changed("no_size", [](json &c) { first_group(c).erase("size"); }),
                          ContainsSubstring("\"size\" is missing"));
        CHECK_THROWS_WITH(read_changed("zero_size", [](json &c) { first_group(c)["size"] = 0; }),
                          ContainsSubstring("\"size\" must be greater than 0 (m)"));
        CHECK_THROWS_WITH(
            read_changed("text_factor", [](json &c) { first_group(c)["kernel_factor"] = "1.3"; }),
            ContainsSubstring("\"kernel_factor\" must be a number"));
        CHECK_THROWS_WITH(
            read_changed("negative_factor", [](json &c) { first_group(c)["kernel_factor"] = -1; }),
            ContainsSubstring("\"kernel_factor\" must be greater than 0"));
    }
    SECTION("no name, no material, not a list")
    {
        CHECK_THROWS_WITH(read_changed("no_name", [](json &c) { first_group(c).erase("name"); }),
                          ContainsSubstring("the particle group has no \"name\""));
        CHECK_THROWS_WITH(
            read_changed("no_material", [](json &c) { first_group(c).erase("material"); }),
            ContainsSubstring("\"material\" is missing"));
        CHECK_THROWS_WITH(read_changed("not_list", [](json &c) { c["particle_groups"] = 3; }),
                          ContainsSubstring("\"particle_groups\" must be a list"));
    }
}

TEST_CASE("editing the materials keeps the particle groups valid")
{
    ParticlesPlaygroundConfiguration configuration =
        ParticlesPlaygroundConfiguration::read_file(data("groups.json"));

    SECTION("renaming a material: its groups follow the new name")
    {
        MaterialDefinition water = configuration.get_materials(MaterialKind::fluid).at(0);
        water.set_name("sea water");
        configuration.replace_material(MaterialKind::fluid, 0, water);
        CHECK(configuration.get_particle_groups().at(0).get_material() == "sea water");
    }
    SECTION("a material used by a group cannot be deleted")
    {
        CHECK_THROWS_WITH(configuration.remove_material(MaterialKind::solid, 0),
                          ContainsSubstring("is used by the particle group \"wall particles\""));
        configuration.remove_particle_group(1);
        configuration.remove_material(MaterialKind::solid, 0); // not used anymore
        CHECK(configuration.get_materials(MaterialKind::solid).empty());
    }
    SECTION("a group cannot be given a material that does not exist")
    {
        ParticleGroupDefinition group = configuration.get_particle_groups().at(0);
        group.set_material("nothing");
        CHECK_THROWS(configuration.replace_particle_group(0, group));
        CHECK(configuration.get_particle_groups().at(0).get_material() == "water");
    }
    SECTION("a size out of range is refused by the group itself")
    {
        ParticleGroupDefinition group = configuration.get_particle_groups().at(0);
        CHECK_THROWS(group.set_size(-0.01));
        CHECK(group.get_size() == 0.01);
    }
}
