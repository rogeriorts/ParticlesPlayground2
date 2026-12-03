#pragma once

#include <configuration/particles_playground_configuration.h>

// The SPH timestep, from calculate_timestep of the original ParticlesPlayground. Only its SPH
// criteria are here: its DEM criteria (contacts between two solids, which need a Young's
// modulus) are not, since this solver has no DEM.
//
// Every pair of particle groups (a group with itself too) where at least one group is of a
// fluid material gives three limits, with h the mean smoothing length of the two groups, and
// the viscosity and density the mean of the two fluids (or those of the fluid, when the other
// group is a solid):
//   velocity (CFL)  velocity_timestep_factor     x h / v
//   viscous         viscous_timestep_factor      x h^2 / (viscosity / density)
//   acceleration    acceleration_timestep_factor x sqrt(h / a)
// v and a are arguments: during the simulation, the largest speed of the particles and the
// size of the gravity. A pair of two solids gives no limit, and a velocity or acceleration of 0
// turns its criterion off.
inline constexpr Real velocity_timestep_factor = 0.25;
inline constexpr Real viscous_timestep_factor = 0.125;
inline constexpr Real acceleration_timestep_factor = 0.05;

// The timestep for the particle groups of `configuration`, in s: the smallest limit of the three
// criteria over all the pairs.
// Throws std::invalid_argument if maximum_velocity or maximum_acceleration is negative or not
// finite (in m/s and m/s2), and std::runtime_error if no particle group is of a fluid material
// (then nothing limits the timestep).
[[nodiscard]] Real calculate_timestep(const ParticlesPlaygroundConfiguration &configuration,
                                      Real maximum_velocity, Real maximum_acceleration);
