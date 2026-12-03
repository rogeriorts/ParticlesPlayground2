#pragma once

#include <cstddef>
#include <cstdint>
#include <data/kernel_type.h>
#include <data/math_operations.h>
#include <data/run_mode.h>
#include <optional>

// The steps of the neighbor search, each for the CPU and the GPU from one implementation (see
// for_each_particle.cuh), based on neighbors_search_sph of the original ParticlesPlayground: a
// grid of cells, the particles sorted by cell, then for each particle the particles of the
// cells around it. `data_bag` is QuantitiesManager::get_data_bag(run_mode). The order of the
// steps, and the arrays they need, are in search_particle_neighbors (solver/neighbor_search.h).

// The grid of the search: cubic cells of `cell_size` from `origin`, cells_x x cells_y x cells_z
// of them. Cell (i, j, k) is number i + cells_x x (j + cells_y x k). A position outside the
// grid goes to the nearest cell.
struct NeighborGrid
{
    Real3 origin{0, 0, 0};
    Real cell_size{1};
    std::int32_t cells_x{1};
    std::int32_t cells_y{1};
    std::int32_t cells_z{1};
};

[[nodiscard]] inline std::size_t number_of_cells(const NeighborGrid &grid)
{
    return static_cast<std::size_t>(grid.cells_x) * static_cast<std::size_t>(grid.cells_y) *
           static_cast<std::size_t>(grid.cells_z);
}

// The box around the active particles
struct ParticleBounds
{
    Real3 lower{0, 0, 0};
    Real3 upper{0, 0, 0};
};

// The reach of the kernel, in smoothing lengths: two particles of smoothing lengths h1 and h2
// are neighbors when closer than (h1 + h2) / 2 x support_radius_factor(kernel), as in the
// original (Wendland: 2 h; quintic: 3 h, for the mean h of the two).
[[nodiscard]] Real support_radius_factor(KernelType kernel_type);

// The box of the active particles (PARTICLE_IS_ACTIVE), none without any
[[nodiscard]] std::optional<ParticleBounds>
launch_active_particles_bounds(void **data_bag, RunMode run_mode, std::size_t number_of_particles);

// GRID_CELL_PARTICLE_COUNTS = 0 for each of the `number_of_cells` cells
void launch_reset_grid_cell_counts_step(void **data_bag, RunMode run_mode,
                                        std::size_t number_of_cells);

// PARTICLE_CELL_INDEX = the cell of each active particle (-1 for the others), and
// GRID_CELL_PARTICLE_COUNTS += 1 for it
void launch_count_particles_per_cell_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_particles,
                                          const NeighborGrid &grid);

// GRID_TO_PARTICLE_MAPPER: each active particle at GRID_CELL_FIRST_PARTICLE of its cell plus
// the particles already placed in it (counted again in GRID_CELL_PARTICLE_COUNTS, which must be
// 0 before, and ends as after launch_count_particles_per_cell_step)
void launch_place_particles_in_cells_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_particles);

// `output[i]` = input[0] + ... + input[i - 1] (an exclusive scan: thrust on the GPU); returns
// the sum of all the inputs. Both arrays are on the side of the run mode.
[[nodiscard]] std::size_t launch_exclusive_scan(const std::int32_t *input, std::int32_t *output,
                                                std::size_t count, RunMode run_mode);

// PARTICLE_NEIGHBORS_COUNT = the number of pairs each particle is home of (see
// launch_store_particle_neighbors_step)
void launch_count_particle_neighbors_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_particles, const NeighborGrid &grid,
                                          KernelType kernel_type);

// PARTICLE_NEIGHBORS: the pairs of each particle from INDEX_OF_FIRST_PARTICLE_NEIGHBOR, each
// pair once. Its home is the particle of larger smoothing length, or, for the same smoothing
// length (within 0.1%), the one of lower index, as in the original.
void launch_store_particle_neighbors_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_particles, const NeighborGrid &grid,
                                          KernelType kernel_type);

// NUMBER_OF_NEIGHBORS = 0 for every particle
void launch_reset_number_of_neighbors_step(void **data_bag, RunMode run_mode,
                                           std::size_t number_of_particles);

// NUMBER_OF_NEIGHBORS += 1 for both particles of each of the first `number_of_pairs` pairs of
// PARTICLE_NEIGHBORS
void launch_count_neighbors_of_pairs_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_pairs);
