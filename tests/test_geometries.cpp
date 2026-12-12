#include <algorithm>
#include <array>
#include <cmath>
#include <configuration/particles_playground_configuration.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gui/configuration_document.h>
#include <iterator>
#include <map>
#include <solver/geometry_import.h>
#include <solver/particles_playground_solver.h>
#include <tuple>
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
std::string bytes_of(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

Real3 cross(const Real3 &u, const Real3 &v)
{
    return {(u.y * v.z) - (u.z * v.y), (u.z * v.x) - (u.x * v.z), (u.x * v.y) - (u.y * v.x)};
}

// A vertex, as a key: the same point from two triangles is the same key
using Point = std::tuple<Real, Real, Real>;
Point key_of(const Real3 &point)
{
    return {point.x, point.y, point.z};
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

TEST_CASE("the largest edge of the open box is the diagonal of a face")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    CHECK(maximum_edge_length(box) == Approx(std::sqrt(2.0)));
    CHECK(maximum_edge_length({}) == 0);
}

TEST_CASE("the triangles are subdivided until no edge is longer than the size, without gaps")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    const Real size = 0.3;
    const std::vector<Triangle> refined = refine_triangles(box, size);

    CHECK(refined.size() > box.size());
    CHECK(maximum_edge_length(refined) <= size * (1 + edge_size_tolerance));

    Real area = 0;
    std::map<std::pair<Point, Point>, int> edges; // times each edge is used
    const Real3 center{0.49, 0.5, 0.5};
    for (const Triangle &triangle : refined)
    {
        const Real3 normal = cross(triangle.b - triangle.a, triangle.c - triangle.a);
        area += norm(normal) / 2;
        // the vertices keep their order: the faces of the box still point out
        const Real3 middle = (triangle.a + triangle.b + triangle.c) * static_cast<Real>(1.0 / 3.0);
        CHECK(dot_product(normal, middle - center) > 0);
        for (const auto &[from, to] : {
                 std::make_pair(triangle.a, triangle.b),
                 std::make_pair(triangle.b, triangle.c),
                 std::make_pair(triangle.c, triangle.a),
             })
        {
            const Point first = key_of(from);
            const Point second = key_of(to);
            ++edges[first < second ? std::make_pair(first, second) : std::make_pair(second, first)];
        }
    }
    CHECK(area == Approx(5.0)); // five faces of 1 m x 1 m
    // conforming: every edge is shared by two triangles, except on the open top (y = 1)
    for (const auto &[edge, uses] : edges)
    {
        const bool on_the_top = std::get<1>(edge.first) == 1 && std::get<1>(edge.second) == 1;
        CHECK(uses == (on_the_top ? 1 : 2));
    }
}

TEST_CASE("a size of the largest edge or more changes nothing, and a wrong size is refused")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    CHECK(refine_triangles(box, maximum_edge_length(box)).size() == box.size());
    CHECK(refine_triangles(box, 100).size() == box.size());
    CHECK_THROWS_AS(refine_triangles(box, 0), std::invalid_argument);
    CHECK_THROWS_AS(refine_triangles(box, -1), std::invalid_argument);
    CHECK_THROWS_WITH(refine_triangles(box, 1e-5), ContainsSubstring("too small"));

    const ImportedGeometry larger = import_geometry(data_file("open_box.stl"), 2.0);
    CHECK(larger.triangles.size() == 10);
    CHECK_THAT(larger.warning, ContainsSubstring("never merged"));
    const ImportedGeometry smaller = import_geometry(data_file("open_box.stl"), 1.0);
    CHECK(smaller.original_count == 10);
    CHECK(smaller.triangles.size() == 20); // only the five diagonals are cut
    CHECK(smaller.warning.empty());
}

TEST_CASE("a written STL file is read back")
{
    const fs::path file = scratch_folder("written") / "box.stl";
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    write_stl_file(file, box);
    const std::vector<Triangle> read = read_stl_file(file);
    REQUIRE(read.size() == box.size());
    CHECK(read[3].b.x == box[3].b.x);
    CHECK(read[3].b.z == box[3].b.z);
}

TEST_CASE("the project folder gets the original and the simulation geometry")
{
    const fs::path project = scratch_folder("stored") / "project";
    const fs::path stored = project / "geometries";
    GeometryDefinition box = geometry("open box", "open_box.stl");
    box.set_maximum_edge_size(0.5);
    const GeometryDefinition other = geometry("a:b", "square.stl"); // not a file name

    CHECK(store_project_geometries({box, other}, PPG_TEST_DATA_DIR, project).empty());
    CHECK(bytes_of(stored / "open box_original.stl") == bytes_of(data_file("open_box.stl")));
    CHECK(read_stl_file(stored / "open box_simulation.stl").size() ==
          refine_triangles(read_stl_file(data_file("open_box.stl")), 0.5).size());
    CHECK(fs::exists(stored / "a_b_original.stl"));
    CHECK(read_stl_file(stored / "a_b_simulation.stl").size() == 2);

    // a file that cannot be read: its copies stay; a removed geometry: its copies go
    const std::vector<std::string> errors =
        store_project_geometries({geometry("open box", "gone.stl")}, PPG_TEST_DATA_DIR, project);
    REQUIRE(errors.size() == 1);
    CHECK_THAT(errors.front(), ContainsSubstring("open box"));
    CHECK(fs::exists(stored / "open box_original.stl"));
    CHECK(!fs::exists(stored / "a_b_original.stl"));
    CHECK(!fs::exists(stored / "a_b_simulation.stl"));
    CHECK(store_project_geometries({}, PPG_TEST_DATA_DIR, project).empty());
    CHECK(!fs::exists(stored / "open box_original.stl"));
}

TEST_CASE("the maximum edge size is in the configuration file, greater than 0")
{
    const fs::path folder = scratch_folder("edge_configuration");
    write(folder / "a.json", R"({ "project_name": "p", "geometries": [
        { "name": "a", "file": "a.stl", "maximum_edge_size": 0.25 },
        { "name": "b", "file": "b.stl" } ] })");
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(folder / "a.json");
    CHECK(configuration.get_geometries()[0].get_maximum_edge_size() == 0.25);
    CHECK(!configuration.get_geometries()[1].get_maximum_edge_size().has_value());
    configuration.write_file(folder / "b.json");
    const auto again = ParticlesPlaygroundConfiguration::read_file(folder / "b.json");
    CHECK(again.get_geometries()[0].get_maximum_edge_size() == 0.25);
    CHECK(!again.get_geometries()[1].get_maximum_edge_size().has_value());

    write(folder / "bad.json", R"({ "project_name": "p", "geometries": [
        { "name": "a", "file": "a.stl", "maximum_edge_size": 0 } ] })");
    CHECK_THROWS_WITH(ParticlesPlaygroundConfiguration::read_file(folder / "bad.json"),
                      ContainsSubstring("\"maximum_edge_size\" must be greater than 0"));
}

TEST_CASE("the document gives a new geometry its largest edge, and refuses a larger one")
{
    const fs::path folder = scratch_folder("edge_document");
    fs::copy_file(data_file("open_box.stl"), folder / "open_box.stl");
    fs::copy_file(data_file("square.stl"), folder / "square.stl");
    ConfigurationDocument document;
    document.save_as(folder / "a.json");
    document.add_geometry(folder / "open_box.stl");
    const auto size = [&document]
    { return document.get_configuration().get_geometries()[0].get_maximum_edge_size(); };
    REQUIRE(size().has_value());
    CHECK(size().value_or(0) == Approx(std::sqrt(2.0)));

    // the value shown with fewer digits is the same size, not a larger one
    CHECK_NOTHROW(document.set_geometries_maximum_edge_size({0}, 1.41421356237));
    document.set_geometries_maximum_edge_size({0}, 0.5);
    CHECK(size() == 0.5);
    CHECK_THROWS_WITH(document.set_geometries_maximum_edge_size({0}, 2.0),
                      ContainsSubstring("cannot be larger"));
    CHECK_THROWS_AS(document.set_geometries_maximum_edge_size({0}, 0), std::runtime_error);
    CHECK_THROWS_AS(document.set_geometries_maximum_edge_size({0}, 1e-5), std::runtime_error);
    CHECK(size() == 0.5); // unchanged

    document.set_geometry_file(0, folder / "square.stl"); // another file, its largest edge
    CHECK(size().value_or(0) == Approx(maximum_edge_length(read_stl_file(folder / "square.stl"))));
    document.add_geometry(folder / "missing.stl"); // cannot be read: no size
    CHECK(!document.get_configuration().get_geometries()[1].get_maximum_edge_size().has_value());
}

TEST_CASE("Initialize Simulation stores the geometries in the project folder")
{
    const fs::path folder = scratch_folder("edge_initialize");
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("p");
    GeometryDefinition box = geometry("box", "open_box.stl");
    box.set_maximum_edge_size(1.0);
    configuration.add_geometry(box);
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(configuration);
    solver.set_geometry_folder(PPG_TEST_DATA_DIR);
    solver.set_project_folder(folder / "p");
    solver.initialize();
    CHECK(read_stl_file(folder / "p" / "geometries" / "box_original.stl").size() == 10);
    CHECK(read_stl_file(folder / "p" / "geometries" / "box_simulation.stl").size() == 20);

    configuration.add_geometry(geometry("lost", "lost.stl"));
    solver.set_configuration(configuration);
    CHECK_THROWS_WITH(solver.initialize(), ContainsSubstring("lost"));
}
