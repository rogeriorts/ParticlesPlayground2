#include <cmath>
#include <limits>
#include <solver/volumetric_source_filling.h>
#include <stdexcept>
#include <string>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

namespace
{
Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

PlaygroundSmartBoxDefinition box(const std::string &name, Real3 lower, Real3 upper)
{
    PlaygroundSmartBoxDefinition definition;
    definition.set_name(name);
    definition.set_box_bounds(lower, upper);
    return definition;
}

// true if `value` is a whole multiple of `spacing` (up to rounding)
bool on_grid(Real value, Real spacing)
{
    const Real steps = value / spacing;
    return std::abs(steps - std::round(steps)) < 1e-6;
}
} // namespace

TEST_CASE("a box is filled with a lattice of the spacing, from the seed to the faces")
{
    // 0.1 x 0.2 x 0.05 m, spacing 0.01: a margin of 0.001 inside each face leaves the centers
    // 0.01 ... 0.09 along x (9), 0.01 ... 0.19 along y (19), 0.01 ... 0.04 along z (4)
    const PlaygroundSmartBoxDefinition water =
        box("water", vector(0, 0, 0), vector(0.1, 0.2, 0.05));
    ParticleInitializationHelper helper;
    const std::size_t added =
        fill_volumetric_source(water, water.get_box_center(), 0.01, 3, helper);
    CHECK(added == std::size_t{9} * 19 * 4);
    REQUIRE(number_of_particles(helper) == added);
    REQUIRE(helper.particle_sizes.size() == added); // one entry per particle in every array
    REQUIRE(helper.particle_group_ids.size() == added);

    const Real3 lower = water.get_box_lower_bounds();
    const Real3 upper = water.get_box_upper_bounds();
    for (std::size_t index = 0; index < added; ++index)
    {
        const Real3 &position = helper.particle_positions.at(index);
        CHECK(position.x >= lower.x + 0.001 - 1e-12);
        CHECK(position.x <= upper.x - 0.001 + 1e-12);
        CHECK(position.y >= lower.y + 0.001 - 1e-12);
        CHECK(position.y <= upper.y - 0.001 + 1e-12);
        CHECK(position.z >= lower.z + 0.001 - 1e-12);
        CHECK(position.z <= upper.z - 0.001 + 1e-12);
        CHECK(on_grid(position.x, 0.01)); // the seed is moved to the global grid
        CHECK(on_grid(position.y, 0.01));
        CHECK(on_grid(position.z, 0.01));
        CHECK(helper.particle_sizes.at(index) == Approx(0.01));
        CHECK(helper.particle_group_ids.at(index) == 3);
    }
    // x runs fastest, then y, then z
    CHECK(helper.particle_positions.at(0).x == Approx(0.01));
    CHECK(helper.particle_positions.at(1).x == Approx(0.02));
    CHECK(helper.particle_positions.at(0).z == Approx(0.01));
}

TEST_CASE("the particles go through the seed moved to the global grid")
{
    // A box that does not start on the grid: the particles still sit on multiples of the
    // spacing, wherever the seed is in the box
    const PlaygroundSmartBoxDefinition shifted =
        box("shifted", vector(0.003, 0.003, 0.003), vector(0.053, 0.053, 0.053));
    ParticleInitializationHelper from_center;
    ParticleInitializationHelper from_corner;
    fill_volumetric_source(shifted, shifted.get_box_center(), 0.01, 0, from_center);
    fill_volumetric_source(shifted, vector(0.0049, 0.0049, 0.0049), 0.01, 0, from_corner);
    CHECK(number_of_particles(from_center) == std::size_t{5} * 5 * 5); // 0.01 ... 0.05 on each axis
    CHECK(number_of_particles(from_center) == number_of_particles(from_corner));
    for (const Real3 &position : from_center.particle_positions)
    {
        CHECK(on_grid(position.x, 0.01));
    }
}

TEST_CASE("a second source adds its particles after those of the first")
{
    ParticleInitializationHelper helper;
    fill_volumetric_source(box("a", vector(0, 0, 0), vector(0.02, 0.02, 0.02)), vector(0, 0, 0),
                           0.01, 0, helper);
    const std::size_t first = number_of_particles(helper);
    fill_volumetric_source(box("b", vector(1, 1, 1), vector(1.02, 1.02, 1.02)), vector(1, 1, 1),
                           0.01, 1, helper);
    CHECK(number_of_particles(helper) == 2 * first);
    CHECK(helper.particle_group_ids.front() == 0);
    CHECK(helper.particle_group_ids.back() == 1);
}

TEST_CASE("a box thinner than the margins gets no particle, a bad spacing is refused")
{
    const PlaygroundSmartBoxDefinition thin =
        box("thin", vector(0.0001, 0, 0), vector(0.0009, 1, 1)); // no multiple of 0.01 inside
    ParticleInitializationHelper helper;
    CHECK(fill_volumetric_source(thin, thin.get_box_center(), 0.01, 0, helper) == 0);
    CHECK(number_of_particles(helper) == 0);

    CHECK_THROWS_AS(fill_volumetric_source(thin, thin.get_box_center(), 0, 0, helper),
                    std::invalid_argument);
    CHECK_THROWS_AS(fill_volumetric_source(thin, thin.get_box_center(),
                                           std::numeric_limits<Real>::quiet_NaN(), 0, helper),
                    std::invalid_argument);
}
