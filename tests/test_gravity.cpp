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

// PPG_TEST_DATA_DIR (tests/test_gravity/) is set by tests/CMakeLists.txt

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
    std::ifstream in(data("gravity.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path = fs::temp_directory_path() / ("ppg2_gravity_" + test_name + ".json");
    {
        std::ofstream out(path);
        out << configuration.dump(4);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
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

TEST_CASE("the gravity is read from the configuration file")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("gravity.json"));
    CHECK(configuration.get_gravity().x == Approx(1.5));
    CHECK(configuration.get_gravity().y == Approx(-3.7));
    CHECK(configuration.get_gravity().z == Approx(0.0));
}

TEST_CASE("without gravity in the file, the gravity is (0, -9.81, 0)")
{
    const auto configuration = read_changed("absent", [](json &c) { c.erase("gravity"); });
    CHECK(configuration.get_gravity().x == Approx(0.0));
    CHECK(configuration.get_gravity().y == Approx(-9.81));
    CHECK(configuration.get_gravity().z == Approx(0.0));

    const ParticlesPlaygroundConfiguration empty;
    CHECK(empty.get_gravity().y == Approx(-9.81));
}

TEST_CASE("the gravity is always written, right after the project name")
{
    const auto configuration = read_changed("written", [](json &c) { c.erase("gravity"); });
    const fs::path path = fs::temp_directory_path() / "ppg2_gravity_written_back.json";
    configuration.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    REQUIRE(written.contains("gravity"));
    CHECK(written.at("gravity").at("y").get<double>() == Approx(-9.81));
    CHECK(std::next(written.begin()).key() == "gravity"); // the second top-level key
}

TEST_CASE("a wrong gravity is refused, and the message says why")
{
    CHECK_THROWS_WITH(read_changed("list", [](json &c) { c["gravity"] = {0, -9.81, 0}; }),
                      ContainsSubstring("gravity: must be written as"));
    CHECK_THROWS_WITH(read_changed("no_y", [](json &c) { c["gravity"].erase("y"); }),
                      ContainsSubstring("gravity: \"y\" is missing"));
    CHECK_THROWS_WITH(read_changed("text_z", [](json &c) { c["gravity"]["z"] = "a"; }),
                      ContainsSubstring("gravity: \"z\" must be a number"));
}

TEST_CASE("setting the gravity keeps it finite")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_gravity(make_vector(0, 0, -1.62)); // the Moon, along z
    CHECK(configuration.get_gravity().z == Approx(-1.62));

    CHECK_THROWS(
        configuration.set_gravity(make_vector(std::numeric_limits<Real>::quiet_NaN(), 0, 0)));
    CHECK_THROWS(
        configuration.set_gravity(make_vector(0, std::numeric_limits<Real>::infinity(), 0)));
    CHECK(configuration.get_gravity().z == Approx(-1.62)); // unchanged
}
