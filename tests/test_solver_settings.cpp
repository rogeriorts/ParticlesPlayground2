#include <configuration/particles_playground_configuration.h>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_solver_settings/) is set by tests/CMakeLists.txt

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
    std::ifstream in(data("solver_settings.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path =
        fs::temp_directory_path() / ("ppg2_solver_settings_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}

json &solver(json &configuration)
{
    return configuration["solver"];
}
} // namespace

TEST_CASE("the solver settings are read from the configuration file")
{
    const auto configuration =
        ParticlesPlaygroundConfiguration::read_file(data("solver_settings.json"));
    CHECK(configuration.get_simulation_time() == Approx(2.5));
    CHECK(configuration.get_output_interval() == Approx(0.05));
}

TEST_CASE("each solver setting left out has its default value")
{
    SECTION("no solver at all")
    {
        const auto configuration = read_changed("absent", [](json &c) { c.erase("solver"); });
        CHECK(configuration.get_simulation_time() == Approx(1.0));
        CHECK(configuration.get_output_interval() == Approx(0.01));
    }
    SECTION("one setting left out, the other kept")
    {
        const auto configuration =
            read_changed("no_interval", [](json &c) { solver(c).erase("output_interval"); });
        CHECK(configuration.get_output_interval() == Approx(0.01));
        CHECK(configuration.get_simulation_time() == Approx(2.5));
    }
    SECTION("a new configuration")
    {
        const ParticlesPlaygroundConfiguration empty;
        CHECK(empty.get_simulation_time() == Approx(1.0));
        CHECK(empty.get_output_interval() == Approx(0.01));
    }
}

TEST_CASE("the solver settings are always written, right after the domain")
{
    const auto configuration = read_changed("written", [](json &c) { c.erase("solver"); });
    const fs::path path = fs::temp_directory_path() / "ppg2_solver_settings_written_back.json";
    configuration.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    REQUIRE(written.contains("solver"));
    CHECK(std::prev(written.end(), 2).key() == "solver"); // then particles
    const auto &settings = written.at("solver");
    CHECK(settings.at("simulation_time").get<double>() == Approx(1.0));
    CHECK(settings.at("output_interval").get<double>() == Approx(0.01));
}

TEST_CASE("wrong solver settings are refused, and the message says why")
{
    SECTION("solver itself")
    {
        CHECK_THROWS_WITH(read_changed("list", [](json &c) { c["solver"] = json::array(); }),
                          ContainsSubstring("solver: must be written as"));
    }
    SECTION("simulation time")
    {
        CHECK_THROWS_WITH(
            read_changed("zero_time", [](json &c) { solver(c)["simulation_time"] = 0; }),
            ContainsSubstring("\"simulation_time\" must be greater than 0"));
        CHECK_THROWS_WITH(
            read_changed("text_time", [](json &c) { solver(c)["simulation_time"] = "long"; }),
            ContainsSubstring("\"simulation_time\" must be a number"));
    }
    SECTION("output interval")
    {
        CHECK_THROWS_WITH(
            read_changed("negative_interval", [](json &c) { solver(c)["output_interval"] = -1; }),
            ContainsSubstring("\"output_interval\" must be greater than 0"));
        CHECK_THROWS_WITH(
            read_changed("text_interval", [](json &c) { solver(c)["output_interval"] = "often"; }),
            ContainsSubstring("\"output_interval\" must be a number"));
    }
}

TEST_CASE("setting the solver settings keeps them valid")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_simulation_time(10.0);
    CHECK_THROWS(configuration.set_simulation_time(-1.0));
    CHECK_THROWS(configuration.set_simulation_time(std::numeric_limits<Real>::infinity()));
    CHECK(configuration.get_simulation_time() == Approx(10.0)); // unchanged

    configuration.set_output_interval(0.5);
    CHECK_THROWS(configuration.set_output_interval(0));
    CHECK_THROWS(configuration.set_output_interval(std::numeric_limits<Real>::quiet_NaN()));
    CHECK(configuration.get_output_interval() == Approx(0.5)); // unchanged
}
