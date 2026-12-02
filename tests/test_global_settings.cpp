#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_global_settings/) is set by tests/CMakeLists.txt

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
    std::ifstream in(data("global_settings.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path =
        fs::temp_directory_path() / ("ppg2_global_settings_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}

json &settings(json &configuration)
{
    return configuration["global_settings"];
}

Real3 make_vector(Real x, Real y, Real z)
{
    Real3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}
} // namespace

TEST_CASE("the global settings are read from the configuration file")
{
    const auto configuration =
        ParticlesPlaygroundConfiguration::read_file(data("global_settings.json"));
    CHECK(configuration.get_gravity().x == Approx(1.5));
    CHECK(configuration.get_gravity().y == Approx(-3.7));
    CHECK(configuration.get_gravity().z == Approx(0.0));
    CHECK(configuration.get_maximum_expected_velocity() == Approx(3.5));
    CHECK(configuration.get_kernel_type() == KernelType::quintic);
}

TEST_CASE("each global setting left out has its default value")
{
    SECTION("no global_settings at all")
    {
        const auto configuration =
            read_changed("absent", [](json &c) { c.erase("global_settings"); });
        CHECK(configuration.get_gravity().x == Approx(0.0));
        CHECK(configuration.get_gravity().y == Approx(-9.81));
        CHECK(configuration.get_gravity().z == Approx(0.0));
        CHECK(configuration.get_maximum_expected_velocity() == Approx(1.0));
        CHECK(configuration.get_kernel_type() == KernelType::wendland);
    }
    SECTION("one setting left out, the others kept")
    {
        const auto configuration =
            read_changed("no_kernel", [](json &c) { settings(c).erase("kernel_type"); });
        CHECK(configuration.get_kernel_type() == KernelType::wendland);
        CHECK(configuration.get_maximum_expected_velocity() == Approx(3.5));
    }
    SECTION("a new configuration")
    {
        const ParticlesPlaygroundConfiguration empty;
        CHECK(empty.get_gravity().y == Approx(-9.81));
        CHECK(empty.get_maximum_expected_velocity() == Approx(1.0));
        CHECK(empty.get_kernel_type() == KernelType::wendland);
    }
}

TEST_CASE("the global settings are always written, right after the project name")
{
    const auto configuration = read_changed("written", [](json &c) { c.erase("global_settings"); });
    const fs::path path = fs::temp_directory_path() / "ppg2_global_settings_written_back.json";
    configuration.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    REQUIRE(written.contains("global_settings"));
    CHECK(std::next(written.begin()).key() == "global_settings"); // the second top-level key
    const auto &global = written.at("global_settings");
    CHECK(global.at("gravity").at("y").get<double>() == Approx(-9.81));
    CHECK(global.at("maximum_expected_velocity").get<double>() == Approx(1.0));
    CHECK(global.at("kernel_type") == "wendland");
}

TEST_CASE("wrong global settings are refused, and the message says why")
{
    SECTION("global_settings itself")
    {
        CHECK_THROWS_WITH(
            read_changed("list", [](json &c) { c["global_settings"] = json::array(); }),
            ContainsSubstring("global_settings: must be written as"));
    }
    SECTION("gravity is now inside global_settings")
    {
        CHECK_THROWS_WITH(read_changed("old_gravity",
                                       [](json &c)
                                       {
                                           c["gravity"] = settings(c)["gravity"];
                                           c.erase("global_settings");
                                       }),
                          ContainsSubstring("gravity: now goes inside \"global_settings\""));
    }
    SECTION("gravity")
    {
        CHECK_THROWS_WITH(
            read_changed("gravity_list", [](json &c) { settings(c)["gravity"] = {0, -9.81, 0}; }),
            ContainsSubstring("global_settings > gravity: must be written as"));
        CHECK_THROWS_WITH(read_changed("no_y", [](json &c) { settings(c)["gravity"].erase("y"); }),
                          ContainsSubstring("global_settings > gravity: \"y\" is missing"));
        CHECK_THROWS_WITH(
            read_changed("text_z", [](json &c) { settings(c)["gravity"]["z"] = "a"; }),
            ContainsSubstring("gravity: \"z\" must be a number"));
    }
    SECTION("maximum expected velocity")
    {
        CHECK_THROWS_WITH(
            read_changed("zero_velocity",
                         [](json &c) { settings(c)["maximum_expected_velocity"] = 0; }),
            ContainsSubstring("\"maximum_expected_velocity\" must be greater than 0"));
        CHECK_THROWS_WITH(read_changed("text_velocity", [](json &c)
                                       { settings(c)["maximum_expected_velocity"] = "fast"; }),
                          ContainsSubstring("\"maximum_expected_velocity\" must be a number"));
    }
    SECTION("kernel type")
    {
        CHECK_THROWS_WITH(
            read_changed("bad_kernel", [](json &c) { settings(c)["kernel_type"] = "gaussian"; }),
            ContainsSubstring(R"("kernel_type" must be "wendland" or "quintic")"));
        CHECK_THROWS_WITH(
            read_changed("number_kernel", [](json &c) { settings(c)["kernel_type"] = 1; }),
            ContainsSubstring(R"("kernel_type" must be "wendland" or "quintic")"));
    }
}

TEST_CASE("setting the global settings keeps them valid")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_gravity(make_vector(0, 0, -1.62)); // the Moon, along z
    CHECK(configuration.get_gravity().z == Approx(-1.62));
    CHECK_THROWS(
        configuration.set_gravity(make_vector(std::numeric_limits<Real>::quiet_NaN(), 0, 0)));
    CHECK_THROWS(
        configuration.set_gravity(make_vector(0, std::numeric_limits<Real>::infinity(), 0)));
    CHECK(configuration.get_gravity().z == Approx(-1.62)); // unchanged

    configuration.set_maximum_expected_velocity(5.0);
    CHECK_THROWS(configuration.set_maximum_expected_velocity(-1.0));
    CHECK_THROWS(
        configuration.set_maximum_expected_velocity(std::numeric_limits<Real>::infinity()));
    CHECK(configuration.get_maximum_expected_velocity() == Approx(5.0)); // unchanged

    configuration.set_kernel_type(KernelType::quintic);
    CHECK(configuration.get_kernel_type() == KernelType::quintic);
}

TEST_CASE("the kernel types have their names in the configuration file")
{
    CHECK(kernel_type_name(KernelType::wendland) == "wendland");
    CHECK(kernel_type_name(KernelType::quintic) == "quintic");
    CHECK(kernel_type_from_name("quintic") == KernelType::quintic);
    CHECK(!kernel_type_from_name("Wendland").has_value()); // the case must match
}
