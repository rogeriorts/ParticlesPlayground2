#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_materials/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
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
    std::ifstream in(data("materials.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path = fs::temp_directory_path() / ("ppg2_materials_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}

json &water(json &configuration)
{
    return configuration["materials"]["fluid_materials"][0];
}

json &steel(json &configuration)
{
    return configuration["materials"]["solid_materials"][0];
}
} // namespace

TEST_CASE("fluid and solid materials are read with their properties")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("materials.json"));
    const auto &fluids = configuration.get_materials(MaterialType::fluid);
    const auto &solids = configuration.get_materials(MaterialType::solid);
    REQUIRE(fluids.size() == 2);
    REQUIRE(solids.size() == 1);

    CHECK(fluids.at(0).get_name() == "water");
    CHECK(fluids.at(0).get_type() == MaterialType::fluid);
    CHECK(fluids.at(0).get_density() == 1000.0);
    CHECK(fluids.at(0).get_viscosity() == 0.001);
    CHECK(fluids.at(1).get_viscosity() == 0.05);

    CHECK(solids.at(0).get_name() == "steel");
    CHECK(solids.at(0).get_type() == MaterialType::solid);
    CHECK(solids.at(0).get_density() == 7850.0);

    const auto found = configuration.find_material("steel");
    CHECK(found == std::make_optional(std::make_pair(MaterialType::solid, std::size_t{0})));
    CHECK(!configuration.find_material("nope").has_value());
}

TEST_CASE("materials are written back exactly, the fluids then the solids")
{
    const auto read = ParticlesPlaygroundConfiguration::read_file(data("materials.json"));
    const fs::path path = fs::temp_directory_path() / "ppg2_materials_written.json";
    read.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    const auto &materials = written.at("materials");
    CHECK(materials.begin().key() == "fluid_materials");
    CHECK(materials.at("fluid_materials").at(0).at("viscosity") == 0.001);
    const auto &solid = materials.at("solid_materials").at(0);
    CHECK(solid.size() == 2); // name and density only
    CHECK(solid.at("density") == 7850.0);
}

TEST_CASE("wrong materials are refused, and the message says where")
{
    SECTION("names must be unique among fluids and solids")
    {
        CHECK_THROWS_WITH(read_changed("same_name", [](json &c) { steel(c)["name"] = "water"; }),
                          ContainsSubstring("materials > solid_materials[0]") &&
                              ContainsSubstring("already used by fluid_materials[0]"));
    }
    SECTION("no name, an empty name")
    {
        CHECK_THROWS_WITH(read_changed("no_name", [](json &c) { water(c).erase("name"); }),
                          ContainsSubstring("the material has no \"name\""));
        CHECK_THROWS_WITH(read_changed("empty_name", [](json &c) { water(c)["name"] = ""; }),
                          ContainsSubstring("\"name\" must not be empty"));
    }
    SECTION("a property missing, not a number, or out of range")
    {
        CHECK_THROWS_WITH(read_changed("no_density", [](json &c) { steel(c).erase("density"); }),
                          ContainsSubstring("\"density\" is missing"));
        CHECK_THROWS_WITH(read_changed("text_density", [](json &c) { water(c)["density"] = "a"; }),
                          ContainsSubstring("\"density\" must be a number"));
        CHECK_THROWS_WITH(
            read_changed("zero_viscosity", [](json &c) { water(c)["viscosity"] = 0; }),
            ContainsSubstring("\"viscosity\" must be greater than 0"));
        CHECK_THROWS_WITH(
            read_changed("no_viscosity", [](json &c) { water(c).erase("viscosity"); }),
            ContainsSubstring("\"viscosity\" is missing"));
    }
    SECTION("only a fluid has a viscosity")
    {
        CHECK_THROWS_WITH(
            read_changed("solid_viscosity", [](json &c) { steel(c)["viscosity"] = 1; }),
            ContainsSubstring("a solid material has no \"viscosity\""));
    }
    SECTION("materials and its lists written the wrong way")
    {
        CHECK_THROWS_WITH(
            read_changed("materials_list", [](json &c) { c["materials"] = json::array(); }),
            ContainsSubstring("materials: must be written as"));
        CHECK_THROWS_WITH(
            read_changed("fluids_not_list", [](json &c) { c["materials"]["fluid_materials"] = 1; }),
            ContainsSubstring("\"fluid_materials\" must be a list"));
    }
}

TEST_CASE("the removed material properties of older files are ignored")
{
    // thermal_properties and youngs_modulus were material properties before; they are not read
    // anymore, and a file that still has them is read without them
    const auto configuration =
        read_changed("old_properties",
                     [](json &c)
                     {
                         water(c)["thermal_properties"] = {{"conductivity", 0.6}};
                         steel(c)["youngs_modulus"] = 2.0e11;
                     });
    CHECK(configuration.get_materials(MaterialType::solid).at(0).get_density() == 7850.0);

    const fs::path path = fs::temp_directory_path() / "ppg2_materials_old_written.json";
    configuration.write_file(path);
    std::ifstream in(path);
    const json written = json::parse(in);
    CHECK(!written.at("materials").at("fluid_materials").at(0).contains("thermal_properties"));
    CHECK(!written.at("materials").at("solid_materials").at(0).contains("youngs_modulus"));
}

TEST_CASE("editing materials keeps them valid")
{
    ParticlesPlaygroundConfiguration configuration =
        ParticlesPlaygroundConfiguration::read_file(data("materials.json"));

    SECTION("a material of the other type cannot replace one")
    {
        MaterialDefinition solid(MaterialType::solid);
        solid.set_name("rock");
        CHECK_THROWS_AS(configuration.replace_material(MaterialType::fluid, 0, solid),
                        std::logic_error);
    }
    SECTION("renaming to a name of the other type is refused")
    {
        MaterialDefinition oil = configuration.get_materials(MaterialType::fluid).at(1);
        oil.set_name("steel");
        CHECK_THROWS(configuration.replace_material(MaterialType::fluid, 1, oil));
        CHECK(configuration.get_materials(MaterialType::fluid).at(1).get_name() == "oil");
    }
    SECTION("a property out of range is refused by the material itself")
    {
        MaterialDefinition water = configuration.get_materials(MaterialType::fluid).at(0);
        CHECK_THROWS(water.set_density(0));
        CHECK(water.get_density() == 1000.0);
        MaterialDefinition steel = configuration.get_materials(MaterialType::solid).at(0);
        CHECK_THROWS_AS(steel.set_viscosity(0.001), std::logic_error); // a solid
    }
    SECTION("removing")
    {
        configuration.remove_material(MaterialType::fluid, 0);
        CHECK(configuration.get_materials(MaterialType::fluid).at(0).get_name() == "oil");
        CHECK_THROWS_AS(configuration.remove_material(MaterialType::solid, 3), std::out_of_range);
    }
}
