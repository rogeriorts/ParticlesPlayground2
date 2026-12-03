#pragma once

#include <cstddef>
#include <cstdint>
#include <data/math_operations.h>
#include <vector>

// The particles while they are being made, before they go to the QuantitiesManager, as the
// ParticleInitializationHelper of the original ParticlesPlayground: one temporary array per
// quantity, one entry per particle. ParticlesPlaygroundSolver::initialize fills it (from the
// volumetric sources), then sets the size of PARTICLE_DATA and copies each array into its
// quantity.
struct ParticleInitializationHelper
{
    std::vector<Real3> particle_positions;
    std::vector<Real> particle_sizes;
    std::vector<std::int16_t> particle_group_ids;
    std::vector<Real3> particle_velocities;
};

// Makes room for `count` more particles (only to avoid reallocations)
inline void reserve_more(ParticleInitializationHelper &helper, std::size_t count)
{
    helper.particle_positions.reserve(helper.particle_positions.size() + count);
    helper.particle_sizes.reserve(helper.particle_sizes.size() + count);
    helper.particle_group_ids.reserve(helper.particle_group_ids.size() + count);
    helper.particle_velocities.reserve(helper.particle_velocities.size() + count);
}

inline void add_particle(ParticleInitializationHelper &helper, const Real3 &position, Real size,
                         std::int16_t particle_group_id, const Real3 &velocity)
{
    helper.particle_positions.push_back(position);
    helper.particle_sizes.push_back(size);
    helper.particle_group_ids.push_back(particle_group_id);
    helper.particle_velocities.push_back(velocity);
}

[[nodiscard]] inline std::size_t number_of_particles(const ParticleInitializationHelper &helper)
{
    return helper.particle_positions.size();
}
