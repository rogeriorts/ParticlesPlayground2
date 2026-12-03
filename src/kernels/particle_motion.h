#pragma once

#include <cstddef>
#include <data/math_operations.h>
#include <data/run_mode.h>

// The steps that move the particles, each for the CPU and the GPU from one implementation
// (see for_each_particle.cuh). `data_bag` is QuantitiesManager::get_data_bag(run_mode): the
// address of every quantity on the side of the run mode, indexed by index_of(quantity).

// PARTICLE_VELOCITIES += gravity x timestep, for every particle
void launch_update_velocities_with_gravity_step(void **data_bag, RunMode run_mode,
                                                std::size_t number_of_particles, Real timestep,
                                                const Real3 &gravity);

// PARTICLE_POSITIONS += PARTICLE_VELOCITIES x timestep, for every particle: with the velocity
// updated just before, this is the semi-implicit (symplectic) Euler scheme
void launch_update_positions_step(void **data_bag, RunMode run_mode,
                                  std::size_t number_of_particles, Real timestep);

// The largest speed (length of the velocity) of the particles, 0 without particles.
// `velocities` is the array of PARTICLE_VELOCITIES on the side of the run mode.
[[nodiscard]] Real launch_maximum_speed(const Real3 *velocities, RunMode run_mode,
                                        std::size_t number_of_particles);
