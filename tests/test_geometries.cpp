#include <algorithm>
#include <array>
#include <cmath>
#include <configuration/particles_playground_configuration.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gui/configuration_document.h>
#include <solver/stl_file.h>
#include <stdexcept>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
namespace fs = std::filesystem;

namespace
{
fs::path data_file(const std::string &name)
{
    return fs::path(PPG_TEST_DATA_DIR) / name;
}

// An empty folder for the files a test writes
fs::path scratch_folder(const std::string &name)
{
    const fs::path folder = fs::temp_directory_path() / "ppg_test_geometries" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

void write(const fs::path &path, const std::string &content)
{
    std::ofstream file(path, std::ios::binary);
    file << content;
}

// The bytes of a value, as they are in memory
template <class T> void append_bytes(std::string &content, const T &value)
{
    std::array<char, sizeof(T)> bytes{};
    std::memcpy(bytes.data(), &value, sizeof(T));
    content.append(bytes.data(), bytes.size());
}

// A binary STL of one triangle (its third vertex at (0, 1, z)), with the given header
std::string binary_stl(const std::string &header, float z, std::uint32_t written_count = 1)
{
    std::string content = header;
    content.resize(80, ' ');
    append_bytes(content, written_count);
    // the normal, then the three vertices
    append_bytes(content, std::array<float, 12>{0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, z});
    content.append(2, '\0');
    return content;
}

GeometryDefinition geometry(const std::string &name, const std::string &file)
{
    GeometryDefinition definition;
    definition.set_name(name);
    definition.set_file(file);
    return definition;
}
} // namespace

TEST_CASE("a binary STL file gives its triangles: the open box of the original")
{
    const std::vector<Triangle> triangles = read_stl_file(data_file("open_box.stl"));
    REQUIRE(triangles.size() == 10); // five faces, open at the top (+y)
    Real3 lower = triangles.front().a;
    Real3 upper = triangles.front().a;
    for (const Triangle &triangle : triangles)
    {
        for (const Real3 &vertex : {triangle.a, triangle.b, triangle.c})
        {
            lower = {
                std::min(lower.x, vertex.x),
                std::min(lower.y, vertex.y),
                std::min(lower.z, vertex.z),
            };
            upper = {
                std::max(upper.x, vertex.x),
                std::max(upper.y, vertex.y),
                std::max(upper.z, vertex.z),
            };
        }
        // no triangle lies in the top face
        CHECK((triangle.a.y != 1 || triangle.b.y != 1 || triangle.c.y != 1));
    }
    CHECK(lower.x == Approx(-0.01));
    CHECK(lower.y == 0);
    CHECK(lower.z == 0);
    CHECK(upper.x == Approx(0.99));
    CHECK(upper.y == 1);
    CHECK(upper.z == 1);
    // the order of the vertices gives the side: the first triangle faces +z
    const Triangle &first = triangles.front();
    const Real3 ab = first.b - first.a;
    const Real3 ac = first.c - first.a;
    CHECK((ab.x * ac.y) - (ab.y * ac.x) > 0);
}

TEST_CASE("an ASCII STL file gives its triangles")
{
    const std::vector<Triangle> triangles = read_stl_file(data_file("square.stl"));
    REQUIRE(triangles.size() == 2);
    CHECK(triangles[0].b.x == 1);
    CHECK(triangles[1].c.y == 1);
    CHECK(triangles[1].c.z == Approx(0.25));
}

TEST_CASE("a binary STL file whose header starts with \"solid\" is still binary")
{
    const fs::path file = scratch_folder("solid_header") / "a.stl";
    write(file, binary_stl("solid made by some program", 0.5F));
    const std::vector<Triangle> triangles = read_stl_file(file);
    REQUIRE(triangles.size() == 1);
    CHECK(triangles[0].c.z == 0.5);
}

TEST_CASE("a file that is not a good STL file is refused, saying why")
{
    const fs::path folder = scratch_folder("bad");
    const auto refused = [&folder](const std::string &content, const std::string &reason)
    {
        write(folder / "bad.stl", content);
        CHECK_THROWS_WITH(read_stl_file(folder / "bad.stl"),
                          ContainsSubstring("bad.stl") && ContainsSubstring(reason));
    };
    CHECK_THROWS_WITH(read_stl_file(folder / "missing.stl"),
                      ContainsSubstring("could not open it"));
    refused("", "not an STL file");
    refused("hello", "not an STL file");
    refused(binary_stl("x", 0, 2), "not an STL file"); // says 2 triangles, has 1
    refused("solid s\n facet\n vertex 0 0 0\n", "cut short");
    refused("solid s\n facet\n vertex 0 0 zero\n endfacet\nendsolid\n", "three numbers");
    refused("solid s\n facet\n vertex 0 0 0\n vertex 1 0 0\n endfacet\nendsolid\n",
            "three vertices");
    refused("solid s\nendsolid s\n", "no triangles");
    refused(binary_stl("x", std::nanf("")), "not a finite number");
}

TEST_CASE("the configuration reads, checks and writes the geometries")
{
    const fs::path folder = scratch_folder("configuration");
    write(folder / "a.json", R"({ "project_name": "p",
        "geometries": [ { "name": "open box", "file": "open_box.stl" },
                        { "name": "other", "file": "stl/other.stl" } ] })");
    ConfigurationReadReport report;
    auto configuration = ParticlesPlaygroundConfiguration::read_file(folder / "a.json", report);
    REQUIRE(configuration.get_geometries().size() == 2);
    CHECK(configuration.get_geometries()[1].get_name() == "other");
    CHECK(configuration.get_geometries()[1].get_file() == "stl/other.stl");
    CHECK(configuration.find_geometry("open box") == 0);
    CHECK(std::any_of(report.keys.begin(), report.keys.end(),
                      [](const auto &key) { return key.key == "geometries"; }));

    configuration.write_file(folder / "b.json");
    const auto again = ParticlesPlaygroundConfiguration::read_file(folder / "b.json");
    REQUIRE(again.get_geometries().size() == 2);
    CHECK(again.get_geometries()[0].get_file() == "open_box.stl");

    // names are unique and not empty, and there must be a file
    CHECK_THROWS_AS(configuration.add_geometry(geometry("other", "x.stl")), std::runtime_error);
    CHECK_THROWS_AS(configuration.add_geometry(geometry("", "x.stl")), std::runtime_error);
    CHECK_THROWS_AS(configuration.add_geometry(geometry("new", "")), std::runtime_error);
    CHECK_THROWS_AS(configuration.replace_geometry(5, geometry("new", "x.stl")), std::out_of_range);
    CHECK_NOTHROW(configuration.replace_geometry(1, geometry("other", "x.stl")));
    configuration.remove_geometry(0);
    CHECK(configuration.get_geometries().size() == 1);

    write(folder / "bad.json", R"({ "project_name": "p", "geometries": [ { "name": "a" } ] })");
    CHECK_THROWS_WITH(ParticlesPlaygroundConfiguration::read_file(folder / "bad.json"),
                      ContainsSubstring("geometries[0]: \"file\" is missing"));
    write(folder / "bad.json", R"({ "project_name": "p", "geometries": {} })");
    CHECK_THROWS_WITH(ParticlesPlaygroundConfiguration::read_file(folder / "bad.json"),
                      ContainsSubstring("must be a list"));

    const auto keys = ParticlesPlaygroundConfiguration::top_level_keys();
    const auto box_regions = std::find(keys.begin(), keys.end(), "box_regions");
    CHECK(*(box_regions + 1) == "geometries");
}

TEST_CASE("relative STL paths are taken from the folder of the configuration file")
{
    const fs::path folder = fs::temp_directory_path() / "project";
    CHECK(geometry_file_path(geometry("a", "stl/a.stl"), folder) == folder / "stl" / "a.stl");
    CHECK(geometry_file_text(folder / "stl" / "a.stl", folder) == "stl/a.stl");
    const fs::path outside = fs::temp_directory_path() / "elsewhere" / "a.stl";
    CHECK(geometry_file_text(outside, folder) == outside.generic_string());
    CHECK(geometry_file_path(geometry("a", outside.generic_string()), folder) == outside);
    CHECK(geometry_file_text(outside, fs::path()) == outside.generic_string());
}

TEST_CASE("the document adds STL files, and keeps their paths right when saved elsewhere")
{
    const fs::path first = scratch_folder("document_first");
    const fs::path second = scratch_folder("document_second");
    ConfigurationDocument document;
    document.save_as(first / "a.json");

    CHECK(document.add_geometry(first / "open_box.stl") == 0);
    CHECK(document.add_geometry(first / "stl" / "open_box.stl") == 1);
    CHECK(document.is_modified());
    const auto geometries = [&document]() -> const std::vector<GeometryDefinition> &
    { return document.get_configuration().get_geometries(); };
    CHECK(geometries()[0].get_name() == "open_box");
    CHECK(geometries()[0].get_file() == "open_box.stl");
    CHECK(geometries()[1].get_name() == "open_box 2");
    CHECK(geometries()[1].get_file() == "stl/open_box.stl");

    // saved into another folder: the same files
    document.save_as(second / "a.json");
    CHECK(geometry_file_path(geometries()[0], document.get_folder()) == first / "open_box.stl");
    CHECK(geometries()[0].get_file() == (first / "open_box.stl").generic_string());

    document.set_geometry_file(0, second / "new.stl");
    CHECK(geometries()[0].get_file() == "new.stl");
    document.save();
    document.replace_geometry(0, geometries()[0]); // the same: no change
    CHECK(!document.is_modified());

    document.remove_items({}, {}, {}, {}, {}, {0, 1});
    CHECK(geometries().empty());
    CHECK(document.is_modified());
}
