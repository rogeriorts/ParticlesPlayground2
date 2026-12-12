#pragma once

#include <cstddef>
#include <data/kernel_type.h>
#include <data/run_mode.h>
#include <kernels/neighbor_search.h>
#include <solver/neighbor_grid.h>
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

// Before the first search of a run, once: checks that PARTICLE_POSITIONS, PARTICLE_GROUP_IDS and
// PARTICLE_IS_ACTIVE are on the side of `run_mode` and PARTICLE_GROUP_SMOOTHING_LENGTHS there
// and on the CPU (std::logic_error otherwise), and that there are not more particles than a pair
// can name (std::runtime_error); then makes the arrays of the search be on that side.
void prepare_neighbor_search(QuantitiesManager &quantities, RunMode run_mode);

// Searches the neighbors of the particles of `quantities`, on the side of `run_mode`. It runs
// during the simulation, so it does not check its quantities: prepare_neighbor_search does, once,
// before. Removed particles (PARTICLE_IS_ACTIVE false) are left out: they have no neighbors and
// are nobody's neighbor. Resizes GRID_DATA and PARTICLE_NEIGHBORS_DATA when they are too small
// (they only grow).
NeighborSearchSummary search_particle_neighbors(QuantitiesManager &quantities, RunMode run_mode,
                                                KernelType kernel_type);
