#include <cmath>
#include <cstdint>
#include <cuda_runtime_api.h>
#include <kernels/sph_kernel_function.h>
#include <solver/neighbor_search.h>
#include <solver/sph_density.h>
#include <stdexcept>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Catch::Approx;

namespace
{
bool has_gpu()
{
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

RunMode run_mode_to_test()
{
    const RunMode run_mode = GENERATE(RunMode::cpu, RunMode::gpu);
    if (run_mode == RunMode::gpu && !has_gpu())
    {
        SKIP("no CUDA device");
    }
    return run_mode;
}

Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

// Particles, as the solver has them
struct Particles
{
    std::vector<Real3> positions;
    std::vector<std::int16_t> groups;
    std::vector<char> active;            // 1 or 0 (std::vector<bool> has no array)
    std::vector<Real> smoothing_lengths; // per group
    std::vector<Real> masses;            // per group
};

// The quantities the search and the density need, on the side of the run mode
void load(QuantitiesManager &quantities, const Particles &particles, RunMode run_mode)
{
    quantities.reset();
    quantities.set_scope_size(QuantityScope::particle_data, particles.positions.size());
    quantities.set_scope_size(QuantityScope::particle_group_data,
                              particles.smoothing_lengths.size());
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_positions,
                                                    particles.positions, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_ids, particles.groups,
                                                    RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_smoothing_lengths,
                                                    particles.smoothing_lengths, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_masses,
                                                    particles.masses, RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    for (std::size_t index = 0; index < particles.active.size(); ++index)
    {
        active[index] = particles.active[index] != 0;
    }
    if (run_mode == RunMode::gpu)
    {
        for (const Quantity quantity : {
                 Quantity::particle_positions,
                 Quantity::particle_group_ids,
                 Quantity::particle_group_smoothing_lengths,
                 Quantity::particle_group_masses,
                 Quantity::particle_is_active,
             })
        {
            quantities.copy_quantity_to_gpu(quantity);
        }
    }
}

// The neighbor search then the density, read on the CPU
std::vector<Real> densities_of(QuantitiesManager &quantities, RunMode run_mode,
                               KernelType kernel_type)
{
    const NeighborSearchSummary summary =
        search_particle_neighbors(quantities, run_mode, kernel_type);
    calculate_particle_densities(quantities, run_mode, kernel_type, summary.number_of_pairs);
    if (run_mode == RunMode::gpu)
    {
        quantities.copy_quantity_to_cpu(Quantity::particle_calculated_densities);
    }
    const auto *densities =
        quantities.get_quantity<Real>(Quantity::particle_calculated_densities, RunMode::cpu);
    return {densities, densities + quantities.get_scope_size(QuantityScope::particle_data)};
}

// The density of every particle by comparing all of them: mass x the kernel of every active
// particle (itself included) at the mean smoothing length
std::vector<Real> brute_force_densities(const Particles &particles, KernelType kernel)
{
    const std::size_t count = particles.positions.size();
    std::vector<Real> densities(count, 0);
    for (std::size_t a = 0; a < count; ++a)
    {
        if (particles.active.at(a) == 0)
        {
            continue;
        }
        const Real ha = particles.smoothing_lengths.at(particles.groups.at(a));
        Real sum = 0;
        for (std::size_t b = 0; b < count; ++b)
        {
            if (particles.active.at(b) == 0)
            {
                continue;
            }
            const Real hb = particles.smoothing_lengths.at(particles.groups.at(b));
            const Real distance = norm(particles.positions.at(a) - particles.positions.at(b));
            sum += calculate_kernel(distance, (ha + hb) * static_cast<Real>(0.5), kernel);
        }
        densities.at(a) = sum * particles.masses.at(particles.groups.at(a));
    }
    return densities;
}

// A cube of n x n x n particles `spacing` apart, of water (1000 kg/m3): the mass of a
// particle is 1000 x spacing^3, and its smoothing length `factor` x spacing
Particles water_lattice(int n, Real spacing, Real factor)
{
    Particles particles;
    particles.smoothing_lengths = {factor * spacing};
    particles.masses = {1000 * spacing * spacing * spacing};
    for (int k = 0; k < n; ++k)
    {
        for (int j = 0; j < n; ++j)
        {
            for (int i = 0; i < n; ++i)
            {
                particles.positions.push_back(vector(i * spacing, j * spacing, k * spacing));
                particles.groups.push_back(0);
                particles.active.push_back(1);
            }
        }
    }
    return particles;
}

// The same numbers on every run, from 0 to 1 (a 64 bit linear congruential generator)
class FixedSequence
{
  public:
    Real next()
    {
        state = (state * 6364136223846793005ULL) + 1442695040888963407ULL;
        return static_cast<Real>(state >> 11U) / static_cast<Real>(1ULL << 53U);
    }

  private:
    std::uint64_t state{2024};
};

// The integral of the kernel over the space, 4 pi r^2 W(r) from 0 to its support (Simpson)
Real kernel_integral(KernelType kernel, Real smoothing_length)
{
    const Real support = support_radius_factor(kernel) * smoothing_length;
    const int intervals = 2000; // even
    const Real step = support / intervals;
    Real sum = 0;
    for (int index = 0; index <= intervals; ++index)
    {
        const Real r = step * index;
        Real weight = index % 2 == 1 ? 4 : 2; // Simpson: 1 4 2 4 ... 2 4 1
        if (index == 0 || index == intervals)
        {
            weight = 1;
        }
        sum += weight * 4 * static_cast<Real>(sph_pi) * r * r *
               calculate_kernel(r, smoothing_length, kernel);
    }
    return sum * step / 3;
}
} // namespace

TEST_CASE("the kernels are normalized and end at their support")
{
    const KernelType kernel = GENERATE(KernelType::wendland, KernelType::quintic);
    const Real h = GENERATE(0.01, 0.5, 2.0);
    CHECK(kernel_integral(kernel, h) == Approx(1.0).epsilon(1e-6));

    const Real support = support_radius_factor(kernel) * h;
    CHECK(calculate_kernel(support, h, kernel) == 0.0);
    CHECK(calculate_kernel(support * 1.5, h, kernel) == 0.0);
    CHECK(calculate_kernel(support * 0.99, h, kernel) > 0.0);
    // it decreases with the distance
    CHECK(calculate_kernel(0.5 * h, h, kernel) < calculate_kernel(0.25 * h, h, kernel));
}

TEST_CASE("the kernels at distance zero")
{
    const Real h = 0.02;
    const Real pi = static_cast<Real>(sph_pi);
    // Wendland: 21 / (256 pi h^3) x 2^4 x 1; quintic: (3^5 - 6 x 2^5 + 15) / (120 pi h^3)
    CHECK(calculate_kernel(0, h, KernelType::wendland) == Approx(21.0 / (16.0 * pi * h * h * h)));
    CHECK(calculate_kernel(0, h, KernelType::quintic) == Approx(66.0 / (120.0 * pi * h * h * h)));
}

TEST_CASE("inside a lattice of water particles the density is about 1000 kg/m3")
{
    const RunMode run_mode = run_mode_to_test();
    const KernelType kernel = GENERATE(KernelType::wendland, KernelType::quintic);
    // 9 x 9 x 9: the center is 4 spacings from the faces, beyond the quintic support (3.9)
    const Particles particles = water_lattice(9, 0.01, 1.3);
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    const std::vector<Real> densities = densities_of(quantities, run_mode, kernel);

    const std::size_t center = 4 + (9 * 4) + (81 * 4);
    // the lattice sum of the kernels at h = 1.3 spacings: 1009.5 (Wendland), 999.9 (quintic)
    CHECK(densities.at(center) == Approx(1000.0).epsilon(0.015));
    // a corner misses most of its neighbors
    CHECK(densities.at(0) < 0.5 * densities.at(center));
}

TEST_CASE("the density is the mass times the kernel sum over the particle and its neighbors")
{
    const RunMode run_mode = run_mode_to_test();
    const KernelType kernel = GENERATE(KernelType::wendland, KernelType::quintic);
    // At random in a cube of 0.1 m: two groups (smoothing lengths 0.01 and 0.02 m, masses 1 and
    // 8 g), one particle in seven removed
    FixedSequence random;
    Particles particles;
    particles.smoothing_lengths = {0.01, 0.02};
    particles.masses = {0.001, 0.008};
    for (std::size_t index = 0; index < 400; ++index)
    {
        const Real x = 0.1 * random.next();
        const Real y = 0.1 * random.next();
        const Real z = 0.1 * random.next();
        particles.positions.push_back(vector(x, y, z));
        particles.groups.push_back(static_cast<std::int16_t>(index % 3 == 0 ? 1 : 0));
        particles.active.push_back(index % 7 == 0 ? 0 : 1);
    }
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    const std::vector<Real> densities = densities_of(quantities, run_mode, kernel);
    const std::vector<Real> expected = brute_force_densities(particles, kernel);

    for (std::size_t index = 0; index < particles.positions.size(); ++index)
    {
        CHECK(densities.at(index) == Approx(expected.at(index)).epsilon(1e-9));
        if (particles.active.at(index) == 0)
        {
            CHECK(densities.at(index) == 0.0); // removed
        }
    }
}

TEST_CASE("a particle without neighbors has its own kernel times its mass")
{
    const RunMode run_mode = run_mode_to_test();
    Particles particles;
    particles.smoothing_lengths = {0.01};
    particles.masses = {0.5};
    particles.positions = {vector(0, 0, 0), vector(1, 0, 0), vector(0.005, 0, 0)};
    particles.groups = {0, 0, 0};
    particles.active = {1, 1, 0}; // the close one is removed: it counts for nobody
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    const std::vector<Real> densities = densities_of(quantities, run_mode, KernelType::wendland);
    const Real alone = 0.5 * calculate_kernel(0, 0.01, KernelType::wendland);
    CHECK(densities.at(0) == Approx(alone));
    CHECK(densities.at(1) == Approx(alone));
    CHECK(densities.at(2) == 0.0);
}

TEST_CASE("the density needs the masses of the particle groups")
{
    const Particles particles = water_lattice(2, 0.01, 1.3);
    QuantitiesManager quantities;
    load(quantities, particles, RunMode::cpu);
    const NeighborSearchSummary summary =
        search_particle_neighbors(quantities, RunMode::cpu, KernelType::wendland);
    quantities.disable_quantity(Quantity::particle_group_masses);
    CHECK_THROWS_AS(calculate_particle_densities(quantities, RunMode::cpu, KernelType::wendland,
                                                 summary.number_of_pairs),
                    std::logic_error);
}
