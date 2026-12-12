#pragma once

#include <data/math_operations.h>
#include <data/neighbors_pair.h>
#include <vector>

// The search of the vertices of the triangles that are at the same place (weld_vertices of
// solver/triangle_mesh.h), with the grid search of the kernels and the rule of points within a
// radius, on the CPU and on arrays of its own.

// Every pair of `points` not farther than `radius` from each other, each once (home_id the
// lower index). Throws std::invalid_argument if the radius is not greater than 0.
[[nodiscard]] std::vector<NeighborsPair> search_points_within(const std::vector<Real3> &points,
                                                              Real radius);
