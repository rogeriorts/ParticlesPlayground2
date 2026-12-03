#pragma once

#include <cstddef>
#include <data/math_operations.h>
#include <data/run_mode.h>

// The steps that move the particles, each for the CPU and the GPU from one implementation
// (see for_each_particle.cuh). `data_bag` is QuantitiesManager::get_data_bag(run_mode): the
// address of every quantity on the side of the run mode, indexed by index_of(quantity).

// Removed particles (PARTICLE_IS_ACTIVE false) are skipped by every step: they keep the
// position and velocity they had when they left the domain.

// PARTICLE_VELOCITIES += gravity x timestep, for every active particle
void launch_update_velocities_with_gravity_step(void **data_bag, RunMode run_mode,
                                                std::size_t number_of_particles, Real timestep,
                                                const Real3 &gravity);

// PARTICLE_POSITIONS += PARTICLE_VELOCITIES x timestep, for every active particle: with the
// velocity updated just before, this is the semi-implicit (symplectic) Euler scheme
void launch_update_positions_step(void **data_bag, RunMode run_mode,
                                  std::size_t number_of_particles, Real timestep);

// Removes the particles that left the domain: PARTICLE_IS_ACTIVE becomes false for every
// particle whose position is outside the box from lower_bounds to upper_bounds (a particle on
// a face is inside). A removed particle stays removed.
void launch_deactivate_particles_outside_domain_step(void **data_bag, RunMode run_mode,
                                                     std::size_t number_of_particles,
                                                     const Real3 &lower_bounds,
                                                     const Real3 &upper_bounds);

// The largest speed (length of the velocity) of the active particles, 0 without any
[[nodiscard]] Real launch_maximum_speed(void **data_bag, RunMode run_mode,
                                        std::size_t number_of_particles);
