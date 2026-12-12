#pragma once

#include <cstddef>
#include <data/kernel_type.h>
#include <data/run_mode.h>

// The steps of the SPH density, each for the CPU and the GPU from one implementation (see
// for_each_particle.cuh), based on launch_calculate_sph_kernel_sum_step and
// launch_calculate_density_massoud of the original ParticlesPlayground: the kernel sum of each
// particle, then its density = kernel sum x mass. `data_bag` is
// QuantitiesManager::get_data_bag(run_mode); the order of the steps is in
// calculate_particle_densities (solver/sph_density.h).

// SPH_KERNEL_SUM = W(0, h) of each active particle (its own contribution), 0 if removed
void launch_initialize_kernel_sum_step(void **data_bag, RunMode run_mode,
                                       std::size_t number_of_particles, KernelType kernel_type);

// SPH_KERNEL_SUM += W(r, (h1 + h2) / 2) for both particles of each of the first
// `number_of_pairs` pairs of PARTICLE_NEIGHBORS (atomic adds on the GPU)
void launch_add_kernel_sum_of_pairs_step(void **data_bag, RunMode run_mode,
                                         std::size_t number_of_pairs, KernelType kernel_type);

// PARTICLE_CALCULATED_DENSITIES = SPH_KERNEL_SUM x PARTICLE_GROUP_MASSES of the group (0 for
// the removed particles)
void launch_calculate_density_step(void **data_bag, RunMode run_mode,
                                   std::size_t number_of_particles);
