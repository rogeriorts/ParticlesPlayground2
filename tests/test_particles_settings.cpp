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

// PPG_TEST_DATA_DIR (tests/test_particles_settings/) is set by tests/CMakeLists.txt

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

fs::path write_changed(const std::string &test_name, const json &configuration)
{
    const fs::path path =
        fs::temp_directory_path() / ("ppg2_particles_settings_" + test_name + ".json");
    std::ofstream out(path);
    out << configuration.dump(4);
    return path;
}

// The file of this test, changed by `change`, written to a temporary file and read back.
template <typename Change>
ParticlesPlaygroundConfiguration read_changed(const std::string &test_name, Change change,
                                              ConfigurationReadReport *report = nullptr)
{
    std::ifstream in(data("particles.json"));
    json configuration = json::parse(in);
    change(configuration);
    const fs::path path = write_changed(test_name, configuration);
    if (report != nullptr)
    {
        return ParticlesPlaygroundConfiguration::read_file(path, *report);
    }
    return ParticlesPlaygroundConfiguration::read_file(path);
}
} // namespace

TEST_CASE("the opacity of the particles is read from its visualization settings")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("particles.json"));
    CHECK(configuration.get_particles_opacity() == Approx(0.35));
}

TEST_CASE("the opacity of the particles has a default")
{
    SECTION("no particles key")
    {
        const auto configuration = read_changed("absent", [](json &c) { c.erase("particles"); });
        CHECK(configuration.get_particles_opacity() == Approx(1.0));
    }
    SECTION("particles without visualization settings: they are added, and reported")
    {
        ConfigurationReadReport report;
        const auto configuration =
            read_changed("no_settings", [](json &c) { c["particles"] = json::object(); }, &report);
        CHECK(configuration.get_particles_opacity() == Approx(1.0));
        CHECK(report.added_defaults ==
              std::vector<std::string>{
                  "particles > visualization_settings > opacity = 1.0",
                  "particles > visualization_settings > color_by = \"none\"",
                  "particles > visualization_settings > color_component = \"magnitude\""});
        CHECK(!configuration.get_particles_coloring().quantity.has_value());
    }
}

TEST_CASE("the opacity of the particles is always written, as the last top-level key")
{
    const auto configuration = read_changed("written", [](json &c) { c.erase("particles"); });
    const fs::path path = fs::temp_directory_path() / "ppg2_particles_settings_written_back.json";
    configuration.write_file(path);

    std::ifstream in(path);
    const nlohmann::ordered_json written = nlohmann::ordered_json::parse(in);
    REQUIRE(written.contains("particles"));
    CHECK(std::prev(written.end()).key() == "particles");
    CHECK(written.at("particles").at("visualization_settings").at("opacity").get<double>() ==
          Approx(1.0));
}

TEST_CASE("a wrong opacity is refused, and the message says why")
{
    SECTION("not an object")
    {
        CHECK_THROWS_WITH(read_changed("list", [](json &c) { c["particles"] = json::array(); }),
                          ContainsSubstring("particles: must be written as"));
    }
    SECTION("outside visualization_settings")
    {
        CHECK_THROWS_WITH(read_changed("outside", [](json &c) { c["particles"]["opacity"] = 0.5; }),
                          ContainsSubstring("only changes the 3D view"));
    }
    SECTION("out of range or not a number")
    {
        CHECK_THROWS_WITH(
            read_changed("too_high", [](json &c)
                         { c["particles"]["visualization_settings"]["opacity"] = 1.5; }),
            ContainsSubstring("\"opacity\" must be a number from 0"));
        CHECK_THROWS_WITH(
            read_changed("text", [](json &c)
                         { c["particles"]["visualization_settings"]["opacity"] = "half"; }),
            ContainsSubstring("\"opacity\" must be a number from 0"));
    }
}

TEST_CASE("setting the opacity of the particles keeps it from 0 to 1")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_particles_opacity(0);
    configuration.set_particles_opacity(1);
    configuration.set_particles_opacity(0.5);
    CHECK_THROWS(configuration.set_particles_opacity(-0.1));
    CHECK_THROWS(configuration.set_particles_opacity(1.01));
    CHECK_THROWS(configuration.set_particles_opacity(std::numeric_limits<Real>::quiet_NaN()));
    CHECK(configuration.get_particles_opacity() == Approx(0.5)); // unchanged
}

// --- coloring -----------------------------------------------------------------------

TEST_CASE("the coloring of the particles is read from its visualization settings")
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(data("particles.json"));
    const ParticleColoring &coloring = configuration.get_particles_coloring();
    REQUIRE(coloring.quantity.has_value());
    CHECK(coloring.quantity == Quantity::particle_positions);
    CHECK(coloring.component == ColorComponent::y);
}

TEST_CASE("the coloring is written with the opacity, and read back")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("coloring");
    configuration.set_particles_coloring(ParticleColoring{Quantity::particle_sizes, {}});
    const fs::path path = fs::temp_directory_path() / "ppg2_particles_settings_coloring.json";
    configuration.write_file(path);

    std::ifstream in(path);
    const json written = json::parse(in);
    const json &settings = written.at("particles").at("visualization_settings");
    CHECK(settings.at("color_by") == "PARTICLE_SIZES");
    CHECK(settings.at("color_component") == "magnitude");
    CHECK(ParticlesPlaygroundConfiguration::read_file(path).get_particles_coloring() ==
          configuration.get_particles_coloring());
}

TEST_CASE("a scalar quantity, or solid color, keep the component at magnitude")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_particles_coloring(
        ParticleColoring{Quantity::particle_sizes, ColorComponent::z});
    CHECK(configuration.get_particles_coloring().component == ColorComponent::magnitude);
    configuration.set_particles_coloring(ParticleColoring{std::nullopt, ColorComponent::x});
    CHECK(configuration.get_particles_coloring().component == ColorComponent::magnitude);
    configuration.set_particles_coloring(
        ParticleColoring{Quantity::particle_positions, ColorComponent::z});
    CHECK(configuration.get_particles_coloring().component == ColorComponent::z);
}

TEST_CASE("a wrong coloring is refused, and the message says why")
{
    SECTION("a quantity that does not exist")
    {
        CHECK_THROWS_WITH(
            read_changed(
                "unknown_quantity", [](json &c)
                { c["particles"]["visualization_settings"]["color_by"] = "PARTICLE_COLORS"; }),
            ContainsSubstring(R"("color_by" must be "none" or a quantity saved)"));
    }
    SECTION("not text")
    {
        CHECK_THROWS_WITH(
            read_changed("number_quantity",
                         [](json &c) { c["particles"]["visualization_settings"]["color_by"] = 3; }),
            ContainsSubstring("PARTICLE_POSITIONS"));
    }
    SECTION("a component that does not exist")
    {
        CHECK_THROWS_WITH(
            read_changed("bad_component", [](json &c)
                         { c["particles"]["visualization_settings"]["color_component"] = "w"; }),
            ContainsSubstring(R"("color_component" must be "magnitude", "x", "y" or "z")"));
    }
}

TEST_CASE("the coloring options are solid color and every quantity saved on disk")
{
    const std::vector<ParticleColoring> options = coloring_options();
    std::vector<std::string> labels;
    labels.reserve(options.size());
    for (const ParticleColoring &option : options)
    {
        labels.push_back(coloring_label(option));
    }
    CHECK(labels == std::vector<std::string>{"", "PARTICLE_POSITIONS Magnitude",
                                             "PARTICLE_POSITIONS (x)", "PARTICLE_POSITIONS (y)",
                                             "PARTICLE_POSITIONS (z)", "PARTICLE_SIZES",
                                             "PARTICLE_GROUP_IDS", "PARTICLE_VELOCITIES Magnitude",
                                             "PARTICLE_VELOCITIES (x)", "PARTICLE_VELOCITIES (y)",
                                             "PARTICLE_VELOCITIES (z)", "PARTICLE_IS_ACTIVE"});
    CHECK(!options.front().quantity.has_value());
    CHECK(color_component_from_name("y") == ColorComponent::y);
    CHECK(!color_component_from_name("Y").has_value());
}
