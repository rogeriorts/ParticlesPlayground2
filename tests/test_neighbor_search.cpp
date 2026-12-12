#include <algorithm>
#include <cstdint>
#include <cuda_runtime_api.h>
#include <solver/neighbor_search.h>
#include <solver/vertex_search.h>
#include <stdexcept>
#include <utility>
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

// Particles to search, as the solver has them
struct Particles
{
    std::vector<Real3> positions;
    std::vector<std::int16_t> groups;
    std::vector<char> active;            // 1 or 0 (std::vector<bool> has no array)
    std::vector<Real> smoothing_lengths; // per group
};

// The quantities the search needs, on the side of the run mode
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
                 Quantity::particle_is_active,
             })
        {
            quantities.copy_quantity_to_gpu(quantity);
        }
    }
    prepare_neighbor_search(quantities, run_mode);
}

// What the search found, read on the CPU
struct Found
{
    std::vector<std::int32_t> number_of_neighbors;
    std::vector<NeighborsPair> pairs; // as stored
    std::vector<std::int32_t> pairs_count;
    std::vector<std::int32_t> first_pair;
};

Found search(QuantitiesManager &quantities, RunMode run_mode, KernelType kernel_type,
             NeighborSearchSummary *summary_out = nullptr)
{
    const NeighborSearchSummary summary =
        search_particle_neighbors(quantities, run_mode, kernel_type);
    if (summary_out != nullptr)
    {
        *summary_out = summary;
    }
    if (run_mode == RunMode::gpu)
    {
        for (const Quantity quantity : {
                 Quantity::number_of_neighbors,
                 Quantity::particle_neighbors,
                 Quantity::particle_neighbors_count,
                 Quantity::index_of_first_particle_neighbor,
             })
        {
            quantities.copy_quantity_to_cpu(quantity);
        }
    }
    const std::size_t count = quantities.get_scope_size(QuantityScope::particle_data);
    Found found;
    const auto *numbers =
        quantities.get_quantity<std::int32_t>(Quantity::number_of_neighbors, RunMode::cpu);
    const auto *counts =
        quantities.get_quantity<std::int32_t>(Quantity::particle_neighbors_count, RunMode::cpu);
    const auto *firsts = quantities.get_quantity<std::int32_t>(
        Quantity::index_of_first_particle_neighbor, RunMode::cpu);
    found.number_of_neighbors.assign(numbers, numbers + count);
    found.pairs_count.assign(counts, counts + count);
    found.first_pair.assign(firsts, firsts + count);
    if (summary.number_of_pairs > 0)
    {
        const auto *pairs =
            quantities.get_quantity<NeighborsPair>(Quantity::particle_neighbors, RunMode::cpu);
        found.pairs.assign(pairs, pairs + summary.number_of_pairs);
    }
    return found;
}

// Every pair of active particles closer than the reach, by comparing all of them: (lower
// index, higher index), sorted
std::vector<std::pair<int, int>> brute_force_pairs(const Particles &particles, KernelType kernel)
{
    std::vector<std::pair<int, int>> pairs;
    const Real factor = support_radius_factor(kernel);
    const auto count = static_cast<int>(particles.positions.size());
    for (int a = 0; a < count; ++a)
    {
        for (int b = a + 1; b < count; ++b)
        {
            if (particles.active.at(a) == 0 || particles.active.at(b) == 0)
            {
                continue;
            }
            const Real ha = particles.smoothing_lengths.at(particles.groups.at(a));
            const Real hb = particles.smoothing_lengths.at(particles.groups.at(b));
            const Real reach = (ha + hb) * static_cast<Real>(0.5) * factor;
            const Real3 between = particles.positions.at(a) - particles.positions.at(b);
            if (dot_product(between) < reach * reach)
            {
                pairs.emplace_back(a, b);
            }
        }
    }
    return pairs;
}

std::vector<std::pair<int, int>> sorted_pairs(const std::vector<NeighborsPair> &pairs)
{
    std::vector<std::pair<int, int>> result;
    result.reserve(pairs.size());
    for (const NeighborsPair &pair : pairs)
    {
        result.emplace_back(std::min(pair.home_id, pair.near_id),
                            std::max(pair.home_id, pair.near_id));
    }
    std::sort(result.begin(), result.end());
    return result;
}

// A cube of n x n x n particles of one group, `spacing` apart, smoothing length 1.3 x spacing
Particles lattice(int n, Real spacing)
{
    Particles particles;
    particles.smoothing_lengths = {1.3 * spacing};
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

// The same numbers on every run, from 0 to 1 (a 64 bit linear congruential generator: the
// tests need a fixed sequence, not unpredictable numbers)
class FixedSequence
{
  public:
    Real next()
    {
        state = (state * 6364136223846793005ULL) + 1442695040888963407ULL;
        return static_cast<Real>(state >> 11U) / static_cast<Real>(1ULL << 53U);
    }

  private:
    std::uint64_t state{12345};
};

// Particles at random in a cube of 0.1 m, of two groups (smoothing lengths 0.01 and 0.02 m),
// one in seven removed
Particles random_particles(std::size_t count)
{
    FixedSequence random;
    Particles particles;
    particles.smoothing_lengths = {0.01, 0.02};
    for (std::size_t index = 0; index < count; ++index)
    {
        const Real x = 0.1 * random.next();
        const Real y = 0.1 * random.next();
        const Real z = 0.1 * random.next();
        particles.positions.push_back(vector(x, y, z));
        particles.groups.push_back(static_cast<std::int16_t>(index % 3 == 0 ? 1 : 0));
        particles.active.push_back(index % 7 == 0 ? 0 : 1);
    }
    return particles;
}

// The checks every search must pass, against the brute force search
void check_against_brute_force(const Particles &particles, const Found &found, KernelType kernel)
{
    const std::vector<std::pair<int, int>> expected = brute_force_pairs(particles, kernel);
    // the same pairs, each once
    CHECK(sorted_pairs(found.pairs) == expected);

    // NUMBER_OF_NEIGHBORS: every pair a particle is in
    std::vector<std::int32_t> expected_numbers(particles.positions.size(), 0);
    for (const auto &[a, b] : expected)
    {
        ++expected_numbers.at(a);
        ++expected_numbers.at(b);
    }
    CHECK(found.number_of_neighbors == expected_numbers);

    // Each pair is stored by its home: the larger smoothing length, or the lower index, and
    // the pairs of a home start at its INDEX_OF_FIRST_PARTICLE_NEIGHBOR
    for (std::size_t home_id = 0; home_id < particles.positions.size(); ++home_id)
    {
        for (std::int32_t offset = 0; offset < found.pairs_count[home_id]; ++offset)
        {
            const NeighborsPair &pair =
                found.pairs.at(static_cast<std::size_t>(found.first_pair[home_id]) +
                               static_cast<std::size_t>(offset));
            CHECK(pair.home_id == static_cast<std::int32_t>(home_id));
            const Real home_h = particles.smoothing_lengths.at(particles.groups.at(home_id));
            const Real near_h = particles.smoothing_lengths.at(particles.groups.at(pair.near_id));
            CHECK(home_h >= near_h);
            if (home_h == near_h)
            {
                CHECK(pair.home_id < pair.near_id);
            }
        }
    }
}
} // namespace

TEST_CASE("the reach of the kernel is 2 smoothing lengths for Wendland, 3 for the quintic")
{
    CHECK(support_radius_factor(KernelType::wendland) == 2.0);
    CHECK(support_radius_factor(KernelType::quintic) == 3.0);
}

TEST_CASE("the grid covers the active particles with cells of the largest reach")
{
    ParticleBounds bounds;
    bounds.lower = vector(-0.5, 0, 1);
    bounds.upper = vector(0.5, 0.25, 1);
    const NeighborGrid grid = make_neighbor_grid(bounds, 0.1, 100);
    CHECK(grid.cell_size == Approx(0.1));
    CHECK(grid.origin.x == -0.5);
    CHECK(grid.cells_x == 11); // 1 m / 0.1 m, plus the cell of the upper face
    CHECK(grid.cells_y == 3);
    CHECK(grid.cells_z == 1);
    CHECK(number_of_cells(grid) == 33);

    // Few particles far apart: larger cells, at most minimum_grid_cells of them
    bounds.lower = vector(0, 0, 0);
    bounds.upper = vector(1000, 1000, 1000);
    const NeighborGrid coarse = make_neighbor_grid(bounds, 0.01, 10);
    CHECK(number_of_cells(coarse) <= minimum_grid_cells);
    CHECK(coarse.cell_size > 0.01);

    CHECK_THROWS_AS(make_neighbor_grid(bounds, 0, 10), std::invalid_argument);
}

TEST_CASE("a particle inside a lattice has the 80 neighbors within 2.6 spacings (Wendland)")
{
    const RunMode run_mode = run_mode_to_test();
    // smoothing length 1.3 spacings: the neighbors are closer than 2.6 spacings, the lattice
    // points with i^2 + j^2 + k^2 <= 6 (6 + 12 + 8 + 6 + 24 + 24 = 80)
    const Particles particles = lattice(7, 0.01);
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    NeighborSearchSummary summary;
    const Found found = search(quantities, run_mode, KernelType::wendland, &summary);

    const std::size_t center = 3 + (7 * 3) + (49 * 3);
    CHECK(found.number_of_neighbors.at(center) == 80);
    CHECK(found.number_of_neighbors.at(0) < 80); // a corner has fewer
    CHECK(summary.number_of_active == 343);
    check_against_brute_force(particles, found, KernelType::wendland);
}

TEST_CASE("the grid search finds the same neighbors as comparing every pair")
{
    const RunMode run_mode = run_mode_to_test();
    const KernelType kernel = GENERATE(KernelType::wendland, KernelType::quintic);
    const Particles particles = random_particles(400);
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    const Found found = search(quantities, run_mode, kernel);
    REQUIRE(!found.pairs.empty());
    check_against_brute_force(particles, found, kernel);

    // removed particles have no neighbors and are nobody's neighbor
    for (std::size_t index = 0; index < particles.positions.size(); index += 7)
    {
        CHECK(found.number_of_neighbors.at(index) == 0);
    }
}

TEST_CASE("searching again after the particles moved gives the new neighbors")
{
    const RunMode run_mode = run_mode_to_test();
    Particles particles = lattice(5, 0.01);
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    (void)search(quantities, run_mode, KernelType::quintic); // many pairs: room for them

    // Spread apart: fewer pairs, in the room already there
    for (Real3 &position : particles.positions)
    {
        position = position * static_cast<Real>(1.5);
    }
    load(quantities, particles, run_mode);
    (void)search(quantities, run_mode, KernelType::quintic);
    const Found again = search(quantities, run_mode, KernelType::wendland);
    check_against_brute_force(particles, again, KernelType::wendland);
}

TEST_CASE("without active particles nobody has neighbors")
{
    const RunMode run_mode = run_mode_to_test();
    Particles particles = lattice(3, 0.01);
    std::fill(particles.active.begin(), particles.active.end(), 0);
    QuantitiesManager quantities;
    load(quantities, particles, run_mode);
    NeighborSearchSummary summary;
    const Found found = search(quantities, run_mode, KernelType::wendland, &summary);
    CHECK(summary.number_of_pairs == 0);
    CHECK(summary.number_of_active == 0);
    CHECK(std::all_of(found.number_of_neighbors.begin(), found.number_of_neighbors.end(),
                      [](std::int32_t number) { return number == 0; }));
}

TEST_CASE("preparing the search needs the positions, groups, active flags and lengths")
{
    const Particles particles = lattice(2, 0.01);
    QuantitiesManager quantities;
    load(quantities, particles, RunMode::cpu);
    quantities.disable_quantity(Quantity::particle_group_smoothing_lengths);
    CHECK_THROWS_AS(prepare_neighbor_search(quantities, RunMode::cpu), std::logic_error);
}

TEST_CASE("the grid search finds the points within a radius, as comparing every pair")
{
    FixedSequence random;
    std::vector<Real3> points;
    for (int index = 0; index < 300; ++index)
    {
        const Real x = random.next();
        const Real y = random.next();
        const Real z = random.next();
        points.push_back(vector(x, y, z));
    }
    points.push_back(points.front()); // the same point twice
    const Real radius = GENERATE(0.01, 0.15, 2.0);

    std::vector<std::pair<int, int>> expected;
    for (int a = 0; a < static_cast<int>(points.size()); ++a)
    {
        for (int b = a + 1; b < static_cast<int>(points.size()); ++b)
        {
            const Real3 between = points.at(a) - points.at(b);
            if (dot_product(between) <= radius * radius)
            {
                expected.emplace_back(a, b);
            }
        }
    }
    const std::vector<NeighborsPair> found = search_points_within(points, radius);
    CHECK(sorted_pairs(found) == expected);
    CHECK(std::all_of(found.begin(), found.end(),
                      [](const NeighborsPair &pair) { return pair.home_id < pair.near_id; }));
}

TEST_CASE("points exactly at the radius are neighbors, and no point has none")
{
    const std::vector<Real3> points{vector(0, 0, 0), vector(0.5, 0, 0)};
    CHECK(search_points_within(points, 0.5).size() == 1);
    CHECK(search_points_within(points, 0.49).empty());
    CHECK(search_points_within({}, 1.0).empty());
    CHECK_THROWS_AS(search_points_within(points, 0), std::invalid_argument);
}
