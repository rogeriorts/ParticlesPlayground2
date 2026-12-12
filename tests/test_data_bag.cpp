#include <cstdint>
#include <cuda_runtime_api.h>
#include <kernels/data_bag.h>
#include <solver/quantities_manager.h>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

// The type of a quantity comes from quantity_table, at compile time
static_assert(std::is_same_v<QuantityType<Quantity::particle_positions>, Real3>);
static_assert(std::is_same_v<QuantityType<Quantity::particle_sizes>, Real>);
static_assert(std::is_same_v<QuantityType<Quantity::particle_group_ids>, std::int16_t>);
static_assert(std::is_same_v<QuantityType<Quantity::particle_is_active>, bool>);
static_assert(std::is_same_v<QuantityType<Quantity::number_of_neighbors>, std::int32_t>);
static_assert(std::is_same_v<QuantityType<Quantity::particle_neighbors>, NeighborsPair>);
static_assert(std::is_same_v<decltype(std::declval<DataBag>().get<Quantity::particle_velocities>()),
                             Real3 *>);

namespace
{
bool has_gpu()
{
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

// Three particles of two groups on the CPU; the third is removed
void load(QuantitiesManager &quantities)
{
    quantities.reset();
    quantities.set_scope_size(QuantityScope::particle_data, 3);
    quantities.set_scope_size(QuantityScope::particle_group_data, 2);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions,
        std::vector<Real3>{vector(0, 0, 0), vector(3, 4, 0), vector(1, 1, 1)}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_group_ids, std::vector<std::int16_t>{0, 1, 1}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_smoothing_lengths,
                                                    std::vector<Real>{0.01, 0.03}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_masses,
                                                    std::vector<Real>{0.5, 2.0}, RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    active[0] = true;
    active[1] = true;
    active[2] = false;
}
} // namespace

TEST_CASE("the data bag gives each quantity with its type, and the values of a particle")
{
    QuantitiesManager quantities;
    load(quantities);
    const DataBag bag(quantities.get_data_bag(RunMode::cpu));

    CHECK(bag.get<Quantity::particle_positions>() ==
          quantities.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu));
    CHECK(bag.get<Quantity::particle_positions>()[1].y == 4.0);
    CHECK(bag.is_active(0));
    CHECK(!bag.is_active(2));
    CHECK(bag.group_of(1) == 1);
    CHECK(bag.smoothing_length_of(0) == 0.01);
    CHECK(bag.smoothing_length_of(2) == 0.03);
    CHECK(bag.mass_of(0) == 0.5);
    CHECK(bag.mass_of(1) == 2.0);
}

TEST_CASE("the data bag gives the values of both particles of a pair")
{
    QuantitiesManager quantities;
    load(quantities);
    const DataBag bag(quantities.get_data_bag(RunMode::cpu));
    NeighborsPair pair;
    pair.home_id = 1;
    pair.near_id = 0;

    const Pair<std::int16_t> groups = bag.get_pair<Quantity::particle_group_ids>(pair);
    CHECK(groups.home == 1);
    CHECK(groups.neighbor == 0);
    CHECK(bag.mean_smoothing_length(pair) == Approx(0.02));
    CHECK(bag.distance(pair) == Approx(5.0)); // (3, 4, 0) to the origin
}

TEST_CASE("atomic_add adds and returns the old value")
{
    std::int32_t count = 2;
    CHECK(atomic_add(&count, 3) == 2);
    CHECK(count == 5);
    Real sum = 0.5;
    CHECK(atomic_add(&sum, static_cast<Real>(0.25)) == 0.5);
    CHECK(sum == 0.75);
}

TEST_CASE("require_on names the step and the quantity that is missing")
{
    QuantitiesManager quantities;
    load(quantities);
    CHECK_NOTHROW(quantities.require_on(Quantity::particle_positions, RunMode::cpu, "a step"));
    try
    {
        quantities.require_on(Quantity::particle_velocities, RunMode::cpu, "a step");
        FAIL("no exception");
    }
    catch (const std::logic_error &error)
    {
        CHECK(std::string(error.what()) == "a step: PARTICLE_VELOCITIES is not on the CPU");
    }
    // enabled, but not on the GPU
    CHECK_THROWS_AS(quantities.require_on(Quantity::particle_positions, RunMode::gpu, "a step"),
                    std::logic_error);
}

TEST_CASE("make_available_on enables a quantity with its own type, or copies it there")
{
    QuantitiesManager quantities;
    load(quantities);
    quantities.set_scope_size(QuantityScope::particle_neighbors_data, 4);
    // enabled with zeros, of the type of quantity_table
    for (const Quantity quantity : {
             Quantity::sph_kernel_sum,
             Quantity::number_of_neighbors,
             Quantity::particle_neighbors,
             Quantity::particle_velocities,
         })
    {
        quantities.make_available_on(quantity, RunMode::cpu);
        CHECK(quantities.is_on(quantity, RunMode::cpu));
    }
    CHECK(quantities.get_quantity<std::int32_t>(Quantity::number_of_neighbors, RunMode::cpu)[2] ==
          0);
    CHECK(quantities.get_quantity<NeighborsPair>(Quantity::particle_neighbors, RunMode::cpu)[3]
              .near_id == 0);

    // already there: unchanged
    quantities.get_quantity<Real>(Quantity::sph_kernel_sum, RunMode::cpu)[1] = 7;
    quantities.make_available_on(Quantity::sph_kernel_sum, RunMode::cpu);
    CHECK(quantities.get_quantity<Real>(Quantity::sph_kernel_sum, RunMode::cpu)[1] == 7);

    if (!has_gpu())
    {
        SKIP("no CUDA device");
    }
    // only on the CPU: copied to the GPU, and back
    quantities.make_available_on(Quantity::sph_kernel_sum, RunMode::gpu);
    CHECK(quantities.is_on(Quantity::sph_kernel_sum, RunMode::gpu));
    quantities.get_quantity<Real>(Quantity::sph_kernel_sum, RunMode::cpu)[1] = 0;
    quantities.copy_quantity_to_cpu(Quantity::sph_kernel_sum);
    CHECK(quantities.get_quantity<Real>(Quantity::sph_kernel_sum, RunMode::cpu)[1] == 7);
}
