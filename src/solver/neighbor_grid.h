#pragma once

#include <cstddef>
#include <data/math_operations.h>
#include <kernels/neighbor_search.h>

// The grid of a neighbor search, shared by the particle search (solver/neighbor_search.h) and
// the vertex search (solver/vertex_search.h).

// The grid around the items: cells of the largest reach (so the neighbors of an item are in the
// 27 cells around it), enlarged when there would be more than
// max(minimum_grid_cells, cells_per_item x number of items) of them (items far apart, or a reach
// that is tiny compared with them). Throws std::invalid_argument if the reach is not greater
// than 0, and std::runtime_error if no such grid can be made.
inline constexpr std::size_t minimum_grid_cells = 4096;
inline constexpr std::size_t cells_per_item = 4;
[[nodiscard]] NeighborGrid make_neighbor_grid(const ParticleBounds &bounds, Real largest_reach,
                                              std::size_t number_of_items);
