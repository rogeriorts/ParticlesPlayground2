#include <solver/timestep.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
// What the timestep needs to know of a particle group
struct GroupProperties
{
    Real smoothing_length{0};
    bool is_fluid{true};
    Real density{0};
    Real viscosity{0}; // fluids only
};

GroupProperties properties_of(const ParticlesPlaygroundConfiguration &configuration,
                              const ParticleGroupDefinition &group)
{
    // The configuration makes sure the material of a group exists
    const auto found = configuration.find_material(group.get_material());
    if (!found.has_value())
    {
        throw std::logic_error("the material of the particle group \"" + group.get_name() +
                               "\" is missing");
    }
    const MaterialDefinition &material =
        configuration.get_materials(found->first).at(found->second);
    GroupProperties properties;
    properties.smoothing_length = group.get_smoothing_length();
    properties.is_fluid = material.get_type() == MaterialType::fluid;
    properties.density = material.get_density();
    if (properties.is_fluid)
    {
        properties.viscosity = material.get_viscosity();
    }
    return properties;
}

void check_argument(Real value, const std::string &name, const std::string &unit)
{
    if (!std::isfinite(value) || value < 0)
    {
        throw std::invalid_argument("timestep: the " + name + " must be a number of 0 or more (" +
                                    unit + ")");
    }
}
} // namespace

Real calculate_timestep(const ParticlesPlaygroundConfiguration &configuration,
                        Real maximum_velocity, Real maximum_acceleration)
{
    check_argument(maximum_velocity, "maximum velocity", "m/s");
    check_argument(maximum_acceleration, "maximum acceleration", "m/s2");

    std::vector<GroupProperties> groups;
    for (const ParticleGroupDefinition &group : configuration.get_particle_groups())
    {
        groups.push_back(properties_of(configuration, group));
    }

    Real timestep = std::numeric_limits<Real>::infinity();
    bool has_fluid_pair = false;
    for (std::size_t home_index = 0; home_index < groups.size(); ++home_index)
    {
        for (std::size_t other_index = home_index; other_index < groups.size(); ++other_index)
        {
            const GroupProperties &home = groups.at(home_index);
            const GroupProperties &other = groups.at(other_index);
            if (!home.is_fluid && !other.is_fluid)
            {
                continue; // two solids: a DEM contact, which this solver does not have
            }
            has_fluid_pair = true;

            const Real smoothing_length = (home.smoothing_length + other.smoothing_length) / 2;
            Real viscosity = (home.viscosity + other.viscosity) / 2;
            Real density = (home.density + other.density) / 2;
            if (!home.is_fluid)
            {
                viscosity = other.viscosity;
                density = other.density;
            }
            if (!other.is_fluid)
            {
                viscosity = home.viscosity;
                density = home.density;
            }

            if (maximum_velocity > 0) // velocity (CFL)
            {
                timestep = std::min(timestep,
                                    velocity_timestep_factor * smoothing_length / maximum_velocity);
            }
            const Real kinematic_viscosity = viscosity / density; // viscous
            timestep = std::min(timestep, viscous_timestep_factor * smoothing_length *
                                              smoothing_length / kinematic_viscosity);
            if (maximum_acceleration > 0) // acceleration
            {
                timestep =
                    std::min(timestep, acceleration_timestep_factor *
                                           std::sqrt(smoothing_length / maximum_acceleration));
            }
        }
    }
    if (!has_fluid_pair)
    {
        throw std::runtime_error("timestep: there is no particle group of a fluid material, so "
                                 "nothing limits the timestep (add one in particle_groups)");
    }
    return timestep;
}
