#include <cmath>
#include <configuration/particles_playground_configuration.h>
#include <cuda_runtime_api.h>
#include <filesystem>
#include <set>
#include <solver/geometry_import.h>
#include <solver/particles_playground_solver.h>
#include <solver/stl_file.h>
#include <solver/triangle_mesh.h>
#include <string>
#include <tuple>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Catch::Approx;
namespace fs = std::filesystem;

namespace
{
bool has_gpu()
{
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

fs::path data_file(const std::string &name)
{
    return fs::path(PPG_TEST_DATA_DIR) / name;
}

fs::path scratch_folder(const std::string &name)
{
    const fs::path folder = fs::temp_directory_path() / "ppg_test_triangle_mesh" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

GeometryDefinition geometry(const std::string &name, const std::string &file)
{
    GeometryDefinition definition;
    definition.set_name(name);
    definition.set_file(file);
    return definition;
}

// The vertex `vertex_id` of a mesh
Real3 vertex_at(const TriangleMesh &mesh, int vertex_id)
{
    return mesh.vertices.at(static_cast<std::size_t>(vertex_id));
}

bool same_point(const Real3 &a, const Real3 &b, Real tolerance)
{
    return norm(a - b) <= tolerance;
}

// Each triangle of the mesh from `first` has the vertices of the triangles it was made of
void check_vertices(const TriangleMesh &mesh, std::size_t first,
                    const std::vector<Triangle> &triangles, Real tolerance)
{
    REQUIRE(mesh.triangles.size() >= first + triangles.size());
    for (std::size_t index = 0; index < triangles.size(); ++index)
    {
        const int3 ids = mesh.triangles[first + index];
        CHECK(same_point(vertex_at(mesh, ids.x), triangles[index].a, tolerance));
        CHECK(same_point(vertex_at(mesh, ids.y), triangles[index].b, tolerance));
        CHECK(same_point(vertex_at(mesh, ids.z), triangles[index].c, tolerance));
    }
}

// No two vertices of a range are at the same place
void check_distinct(const TriangleMesh &mesh, std::size_t first, std::size_t last)
{
    std::set<std::tuple<long long, long long, long long>> places;
    for (std::size_t index = first; index < last; ++index)
    {
        const Real3 &vertex = mesh.vertices.at(index);
        places.emplace(std::llround(vertex.x * 1e5), std::llround(vertex.y * 1e5),
                       std::llround(vertex.z * 1e5));
    }
    CHECK(places.size() == last - first);
}
} // namespace

TEST_CASE("the open box has 8 vertices shared by its 10 triangles")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    const TriangleMesh mesh = weld_vertices(box);
    CHECK(mesh.triangles.size() == 10);
    CHECK(mesh.vertices.size() == 8);
    check_vertices(mesh, 0, box, 1e-6);
    check_distinct(mesh, 0, mesh.vertices.size());
    // numbered in the order they appear
    CHECK(mesh.triangles.front().x == 0);
    CHECK(mesh.triangles.front().y == 1);
    CHECK(mesh.triangles.front().z == 2);
}

TEST_CASE("a refined geometry has each vertex once")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    const std::vector<Triangle> refined = refine_triangles(box, 0.2);
    const TriangleMesh mesh = weld_vertices(refined);
    CHECK(mesh.triangles.size() == refined.size());
    check_distinct(mesh, 0, mesh.vertices.size());
    check_vertices(mesh, 0, refined, 1e-6);
    // Euler: V - E + F = 1 for a surface with one opening, E = (3 F + boundary edges) / 2
    std::set<std::pair<int, int>> edges;
    for (const int3 &ids : mesh.triangles)
    {
        for (const auto &[from, to] : {
                 std::make_pair(ids.x, ids.y),
                 std::make_pair(ids.y, ids.z),
                 std::make_pair(ids.z, ids.x),
             })
        {
            edges.insert(from < to ? std::make_pair(from, to) : std::make_pair(to, from));
        }
    }
    CHECK(static_cast<long long>(mesh.vertices.size()) - static_cast<long long>(edges.size()) +
              static_cast<long long>(mesh.triangles.size()) ==
          1);
}

TEST_CASE("vertices within a tenth of the smallest edge are one, others are not")
{
    // The second triangle repeats two vertices of the first, 0.05 and 0.15 away (smallest
    // edge 1: tolerance 0.1)
    const std::vector<Triangle> triangles{
        {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}},
        {{1.05, 0, 0}, {1, 1.2, 0}, {0, 1.15, 0}},
    };
    CHECK(minimum_edge_length(triangles) == Approx(1.0).epsilon(0.02));
    const TriangleMesh mesh = weld_vertices(triangles);
    CHECK(mesh.vertices.size() == 5);
    CHECK(mesh.triangles.at(1).x == 1); // joined, with the coordinates of the first
    CHECK(vertex_at(mesh, mesh.triangles.at(1).x).x == 1.0);
    CHECK(mesh.triangles.at(1).z == 4); // 0.15 away: another vertex
}

TEST_CASE("triangles without area are left out")
{
    const std::vector<Triangle> triangles{
        {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}},
        {{0, 0, 0}, {0, 0, 0}, {0, 1, 0}}, // two vertices at the same place
    };
    const TriangleMesh mesh = weld_vertices(triangles);
    CHECK(mesh.triangles.size() == 1);
    CHECK(mesh.vertices.size() == 3);
    CHECK(weld_vertices({}).vertices.empty());
    CHECK(minimum_edge_length({}) == 0);
}

TEST_CASE("several geometries follow each other, and are not joined to one another")
{
    const std::vector<Triangle> box = read_stl_file(data_file("open_box.stl"));
    const std::vector<Triangle> square = read_stl_file(data_file("square.stl"));
    // the box twice at the same place: its vertices are not shared between geometries
    const TriangleMesh mesh = make_geometry_mesh({box, square, box});
    CHECK(mesh.triangles.size() == 10 + 2 + 10);
    CHECK(mesh.vertices.size() == 8 + 4 + 8);
    check_vertices(mesh, 0, box, 1e-6);
    check_vertices(mesh, 10, square, 1e-6);
    check_vertices(mesh, 12, box, 1e-6);
    // each geometry uses its own range of vertex ids
    const auto check_ids = [&mesh](std::size_t from, std::size_t to, int first, int last)
    {
        for (std::size_t index = from; index < to; ++index)
        {
            const int3 ids = mesh.triangles[index];
            for (const int id : {ids.x, ids.y, ids.z})
            {
                CHECK(id >= first);
                CHECK(id < last);
            }
        }
    };
    check_ids(0, 10, 0, 8);
    check_ids(10, 12, 8, 12);
    check_ids(12, 22, 12, 20);
    CHECK(make_geometry_mesh({}).triangles.empty());
}

TEST_CASE("the solver has the triangles of every geometry, in their order, in every output")
{
    const RunMode run_mode = GENERATE(RunMode::cpu, RunMode::gpu);
    if (run_mode == RunMode::gpu && !has_gpu())
    {
        SKIP("no CUDA device");
    }
    const fs::path folder = scratch_folder(run_mode == RunMode::cpu ? "cpu" : "gpu");

    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("p");
    GeometryDefinition box = geometry("box", "open_box.stl");
    box.set_maximum_edge_size(1.0); // 20 triangles
    configuration.add_geometry(geometry("square", "square.stl"));
    configuration.add_geometry(box);
    MaterialDefinition water(MaterialType::fluid);
    water.set_name("water");
    water.set_density(1000);
    water.set_viscosity(0.001);
    configuration.add_material(water);
    ParticleGroupDefinition group;
    group.set_name("g");
    group.set_size(0.01);
    group.set_kernel_factor(1.3);
    group.set_material("water");
    configuration.add_particle_group(group);
    configuration.set_simulation_time(0.02);
    configuration.set_output_interval(0.01);
    configuration.set_run_mode(run_mode);

    ParticlesPlaygroundSolver solver;
    solver.set_configuration(configuration);
    solver.set_geometry_folder(PPG_TEST_DATA_DIR);
    solver.set_project_folder(folder / "p");
    solver.initialize();

    const std::vector<Triangle> square = read_stl_file(data_file("square.stl"));
    const std::vector<Triangle> refined =
        refine_triangles(read_stl_file(data_file("open_box.stl")), 1.0);
    const TriangleMesh expected = make_geometry_mesh({square, refined});
    REQUIRE(expected.triangles.size() == 2 + 20);
    REQUIRE(expected.vertices.size() == 4 + 13); // 8 of the box and the middle of 5 faces

    const auto check = [&expected](const QuantitiesManager &quantities)
    {
        REQUIRE(quantities.get_scope_size(QuantityScope::triangle_data) ==
                expected.triangles.size());
        REQUIRE(quantities.get_scope_size(QuantityScope::vertex_data) == expected.vertices.size());
        const int3 *triangles = quantities.get_quantity<int3>(Quantity::triangles, RunMode::cpu);
        const auto *vertices =
            quantities.get_quantity<Real3>(Quantity::vertex_coordinates, RunMode::cpu);
        for (std::size_t index = 0; index < expected.triangles.size(); ++index)
        {
            CHECK(triangles[index].x == expected.triangles[index].x);
            CHECK(triangles[index].y == expected.triangles[index].y);
            CHECK(triangles[index].z == expected.triangles[index].z);
        }
        for (std::size_t index = 0; index < expected.vertices.size(); ++index)
        {
            CHECK(norm(vertices[index] - expected.vertices[index]) == 0);
        }
    };
    check(solver.get_quantities());

    (void)solver.start_simulation();
    PlaygroundIOManager reader;
    reader.set_project_folder(folder / "p", IOMode::read);
    for (const int output : {0, 2})
    {
        QuantitiesManager read;
        reader.read_output(output, read);
        check(read);
    }
}

TEST_CASE("without geometries there are no triangles")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("p");
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(configuration);
    solver.set_project_folder(scratch_folder("none") / "p");
    solver.initialize();
    CHECK(solver.get_quantities().get_scope_size(QuantityScope::triangle_data) == 0);
    CHECK(!solver.get_quantities().is_enabled(Quantity::triangles));
}
