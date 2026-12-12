#pragma once

#include <cstddef>
#include <data/geometry_definition.h>
#include <data/triangle.h>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// The import of a geometry: the triangles of its STL file (the original geometry) and, from
// them, the triangles of the simulation, whose edges are not longer than the maximum edge size
// of the geometry. Triangles are only subdivided, never merged, so the maximum edge size cannot
// be larger than the largest edge of the file (its default).
//
// Both are stored in the project folder, in geometries/: <name>_original.stl (a copy of the
// file) and <name>_simulation.stl (binary).

// Edges within this relative distance of the limit are not longer than it (STL coordinates are
// single precision, and a size typed with fewer digits means the same size)
inline constexpr Real edge_size_tolerance = 1e-6;
// The most triangles a refined geometry can have
inline constexpr std::size_t maximum_simulation_triangles = 2000000;
inline constexpr const char *project_geometries_folder = "geometries";
inline constexpr const char *original_geometry_suffix = "_original.stl";
inline constexpr const char *simulation_geometry_suffix = "_simulation.stl";

// The length of the longest edge of the triangles (0 without triangles)
[[nodiscard]] Real maximum_edge_length(const std::vector<Triangle> &triangles);

// Whether `maximum_edge_size` is larger than the largest edge `original_maximum_edge`
[[nodiscard]] bool exceeds_original_edge(Real maximum_edge_size, Real original_maximum_edge);

// The triangles subdivided until no edge is longer than `maximum_edge_size`, by cutting the
// longest edge of a triangle at its middle, again and again (longest edge bisection). Whether an
// edge is cut depends on the edge only, so two triangles that share an edge cut it at the same
// points: no gaps or hanging vertices appear. The order of the vertices (the side) is kept.
// Throws std::invalid_argument if the size is not greater than 0, and std::runtime_error if it
// would make more than maximum_simulation_triangles.
[[nodiscard]] std::vector<Triangle> refine_triangles(const std::vector<Triangle> &triangles,
                                                     Real maximum_edge_size);

struct ImportedGeometry
{
    std::vector<Triangle> triangles; // of the simulation
    std::size_t original_count{0};   // triangles of the file
    Real original_maximum_edge{0};   // m
    // A maximum edge size larger than the one of the file (the file changed, or a hand written
    // value): the triangles are then those of the file
    std::string warning;
};

// Reads the STL file and subdivides its triangles to `maximum_edge_size` (none: as they are).
// Throws what read_stl_file and refine_triangles throw.
[[nodiscard]] ImportedGeometry import_geometry(const std::filesystem::path &file,
                                               std::optional<Real> maximum_edge_size);

// Writes a binary STL file (the normals from the order of the vertices). Throws
// std::runtime_error if it cannot be written.
void write_stl_file(const std::filesystem::path &path, const std::vector<Triangle> &triangles);

// The name of a geometry as part of a file name: the characters a file name cannot have are "_"
[[nodiscard]] std::string geometry_file_stem(const std::string &name);

// Writes the original and the simulation geometry of each definition into
// <project_folder>/geometries, and removes there those of geometries that are not listed any
// more. Relative STL paths are taken from `configuration_folder`. A geometry that cannot be
// imported keeps the files it had; returns one message for each such geometry.
[[nodiscard]] std::vector<std::string>
store_project_geometries(const std::vector<GeometryDefinition> &geometries,
                         const std::filesystem::path &configuration_folder,
                         const std::filesystem::path &project_folder);
