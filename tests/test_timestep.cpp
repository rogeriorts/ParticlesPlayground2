#include <cmath>
#include <limits>
#include <solver/timestep.h>
#include <stdexcept>
#include <string>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
MaterialDefinition fluid(const std::string &name, Real density, Real viscosity)
{
    MaterialDefinition material(MaterialType::fluid);
    material.set_name(name);
    material.set_density(density);
    material.set_viscosity(viscosity);
    return material;
}

MaterialDefinition solid(const std::string &name, Real density)
{
    MaterialDefinition material(MaterialType::solid);
    material.set_name(name);
    material.set_density(density);
    return material;
}

ParticleGroupDefinition group(const std::string &name, Real size, Real kernel_factor,
                              const std::string &material)
{
    ParticleGroupDefinition definition;
    definition.set_name(name);
    definition.set_size(size);
    definition.set_kernel_factor(kernel_factor);
    definition.set_material(material);
    return definition;
}

// One group of water: smoothing length 1.3 x 0.01 = 0.013 m, kinematic viscosity 1e-6 m2/s
ParticlesPlaygroundConfiguration water_configuration()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.add_material(fluid("water", 1000, 0.001));
    configuration.add_particle_group(group("water particles", 0.01, 1.3, "water"));
    return configuration;
}
} // namespace

// Each criterion is checked alone by turning the others off: a velocity or an acceleration of 0
// turns its criterion off, and water's viscous criterion (21.125 s) is far above the others.

TEST_CASE("the three criteria of one fluid group follow the original ParticlesPlayground")
{
    const ParticlesPlaygroundConfiguration configuration = water_configuration();
    const Real h = 0.013;
    SECTION("velocity (CFL)")
    {
        CHECK(calculate_timestep(configuration, 2.0, 0) == Approx(0.25 * h / 2.0));
    }
    SECTION("acceleration")
    {
        CHECK(calculate_timestep(configuration, 0, 9.81) == Approx(0.05 * std::sqrt(h / 9.81)));
    }
    SECTION("viscous: it never depends on the arguments")
    {
        CHECK(calculate_timestep(configuration, 0, 0) == Approx(0.125 * h * h / 1e-6));
    }
    SECTION("all three: the smallest")
    {
        CHECK(calculate_timestep(configuration, 2.0, 9.81) == Approx(0.001625));
    }
}

TEST_CASE("every pair of groups counts; a pair of two solids gives no limit")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.add_material(fluid("water", 1000, 0.001));
    configuration.add_material(solid("walls", 2500));
    configuration.add_particle_group(group("water particles", 0.01, 1.3, "water"));
    configuration.add_particle_group(group("tiny walls", 0.0001, 1.0, "walls"));
    // the pair (h = (0.013 + 0.0001) / 2 = 0.00655) is the smallest, not the solid alone
    CHECK(calculate_timestep(configuration, 1.0, 0) == Approx(0.25 * 0.00655));
}

TEST_CASE("without a fluid group, or with wrong arguments, there is no timestep")
{
    const ParticlesPlaygroundConfiguration empty;
    CHECK_THROWS_WITH((void)calculate_timestep(empty, 1.0, 9.81),
                      ContainsSubstring("no particle group of a fluid material"));
    const ParticlesPlaygroundConfiguration configuration = water_configuration();
    CHECK_THROWS_AS((void)calculate_timestep(configuration, -1.0, 9.81), std::invalid_argument);
    CHECK_THROWS_AS(
        (void)calculate_timestep(configuration, std::numeric_limits<Real>::infinity(), 9.81),
        std::invalid_argument);
}
