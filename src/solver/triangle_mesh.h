#pragma once

#include <cstddef>
#include <data/math_operations.h>
#include <data/triangle.h>
#include <vector>
#include <vector_types.h>

// The triangles as the solver has them: a list of vertices, with the coordinates, and a list of
// triangles, each with the ids of its three vertices in the list (the quantities
// VERTEX_COORDINATES and TRIANGLES). The vertices that an STL file repeats for every triangle
// are joined into one.

// Two vertices of a geometry are the same one when not farther than this fraction of the
// smallest edge of its triangles
inline constexpr Real weld_tolerance_fraction = 0.1;

struct TriangleMesh
{
    std::vector<int3> triangles; // the vertex ids of each, in the order of its corners
    std::vector<Real3> vertices;
};

// The length of the shortest edge of the triangles that is not 0 (0 without one)
[[nodiscard]] Real minimum_edge_length(const std::vector<Triangle> &triangles);

// The mesh of one geometry: its vertices not farther than weld_tolerance_fraction x
// minimum_edge_length from each other (found with the grid search, search_points_within) are one
// vertex, with the coordinates of the first of them. Vertices are numbered in the order they
// appear, triangles keep their order. A triangle with two of its vertices joined (no area)
// is left out.
[[nodiscard]] TriangleMesh weld_vertices(const std::vector<Triangle> &triangles);

// The meshes of the geometries, one after the other in their order: the vertex ids of each
// geometry follow those of the previous ones. Vertices are joined within a geometry only.
// Throws std::runtime_error with more than 2147483647 vertices or triangles.
[[nodiscard]] TriangleMesh make_geometry_mesh(const std::vector<std::vector<Triangle>> &geometries);
