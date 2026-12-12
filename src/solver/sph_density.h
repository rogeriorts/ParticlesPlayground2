#pragma once

#include <cstddef>
#include <data/kernel_type.h>
#include <data/run_mode.h>
#include <solver/quantities_manager.h>

// The SPH density of the particles, based on launch_calculate_density_massoud of the original
// ParticlesPlayground: the kernel sum of each particle (W(0, h) for itself plus, for each of its
// neighbors, W(r, (h1 + h2) / 2)) times the mass of its group:
//
//     density_i = mass_i x sum_j W(|x_i - x_j|, (h_i + h_j) / 2)    (j = i and its neighbors)
//
// The neighbors are the pairs of the last neighbor search (search_particle_neighbors), which
// must be up to date: `number_of_pairs` is NeighborSearchSummary::number_of_pairs. Removed
// particles (PARTICLE_IS_ACTIVE false) have a kernel sum and a density of 0.
//
// Before the first density of a run, once: checks that PARTICLE_POSITIONS, PARTICLE_GROUP_IDS,
// PARTICLE_IS_ACTIVE, PARTICLE_GROUP_SMOOTHING_LENGTHS and PARTICLE_GROUP_MASSES are on the side
// of `run_mode` (std::logic_error otherwise), then makes SPH_KERNEL_SUM and
// PARTICLE_CALCULATED_DENSITIES be there.
void prepare_particle_densities(QuantitiesManager &quantities, RunMode run_mode);

// The densities, on the side of `run_mode`. It runs during the simulation, so it does not check
// its quantities: prepare_particle_densities (and prepare_neighbor_search, for
// PARTICLE_NEIGHBORS) do, once, before.
void calculate_particle_densities(QuantitiesManager &quantities, RunMode run_mode,
                                  KernelType kernel_type, std::size_t number_of_pairs);
