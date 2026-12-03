#pragma once

#include <cstddef>
#include <data/kernel_type.h>
#include <data/run_mode.h>
#include <kernels/neighbor_search.h>
#include <solver/quantities_manager.h>

// The neighbor search of the SPH particles, based on neighbors_search_sph of the original
// ParticlesPlayground. One list of neighbors (there are no boundary or solid particles yet):
// PARTICLE_NEIGHBORS holds every pair of particles closer than the reach of the kernel once,
// grouped by home particle (its pairs start at INDEX_OF_FIRST_PARTICLE_NEIGHBOR and there are
// PARTICLE_NEIGHBORS_COUNT of them). NUMBER_OF_NEIGHBORS is then, for each particle, all its
// neighbors (the pairs it is in, as home or not).

// What a search found
struct NeighborSearchSummary
{
    std::size_t number_of_pairs{0};  // entries of PARTICLE_NEIGHBORS in use
    std::size_t number_of_active{0}; // particles in the grid
    NeighborGrid grid;               // the grid used
};

// The grid around the active particles: cells of the largest reach of the kernel (so the
// neighbors of a particle are in the 27 cells around it), enlarged when there would be more than
// max(minimum_grid_cells, cells_per_particle x number of particles) of them (particles far
// apart, without a domain to remove them).
inline constexpr std::size_t minimum_grid_cells = 4096;
inline constexpr std::size_t cells_per_particle = 4;
[[nodiscard]] NeighborGrid make_neighbor_grid(const ParticleBounds &bounds, Real largest_reach,
                                              std::size_t number_of_particles);

// Searches the neighbors of the particles of `quantities`, on the side of `run_mode`, where
// PARTICLE_POSITIONS, PARTICLE_GROUP_IDS, PARTICLE_IS_ACTIVE and
// PARTICLE_GROUP_SMOOTHING_LENGTHS must be (std::logic_error otherwise). Removed particles
// (PARTICLE_IS_ACTIVE false) are left out: they have no neighbors and are nobody's neighbor.
// Enables the other quantities of the search on that side when they are not, and resizes
// GRID_DATA and PARTICLE_NEIGHBORS_DATA when they are too small (they only grow).
NeighborSearchSummary search_particle_neighbors(QuantitiesManager &quantities, RunMode run_mode,
                                                KernelType kernel_type);
