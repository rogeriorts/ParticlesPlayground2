#include <kernels/neighbor_search.h>

#include <kernels/data_bag.h>
#include <kernels/for_each_particle.cuh>

#include <cmath>
#include <numeric>
#include <thrust/execution_policy.h>
#include <thrust/iterator/counting_iterator.h>
#include <thrust/scan.h>
#include <thrust/transform_reduce.h>

namespace
{
__host__ __device__ std::int32_t clamped(std::int32_t value, std::int32_t last)
{
    return value < 0 ? 0 : (value > last ? last : value);
}

// The cell (i, j, k) of a position
__host__ __device__ void cell_of(const Real3 &position, const NeighborGrid &grid, std::int32_t &i,
                                 std::int32_t &j, std::int32_t &k)
{
    i = clamped(static_cast<std::int32_t>(floor((position.x - grid.origin.x) / grid.cell_size)),
                grid.cells_x - 1);
    j = clamped(static_cast<std::int32_t>(floor((position.y - grid.origin.y) / grid.cell_size)),
                grid.cells_y - 1);
    k = clamped(static_cast<std::int32_t>(floor((position.z - grid.origin.z) / grid.cell_size)),
                grid.cells_z - 1);
}

__host__ __device__ std::int32_t cell_number(const NeighborGrid &grid, std::int32_t i,
                                             std::int32_t j, std::int32_t k)
{
    return i + (grid.cells_x * (j + (grid.cells_y * k)));
}

// --- the grid -----------------------------------------------------------------------

struct ResetCellCount
{
    __host__ __device__ static void apply(std::size_t cell_id, std::int32_t *cell_counts)
    {
        cell_counts[cell_id] = 0;
    }
};

struct CountItemInCell
{
    template <class Rule>
    __host__ __device__ static void apply(std::size_t item_id, Rule rule, GridArrays arrays,
                                          NeighborGrid grid)
    {
        if (!rule.takes_part(item_id))
        {
            arrays.cell_of_item[item_id] = -1;
            return;
        }
        std::int32_t i = 0;
        std::int32_t j = 0;
        std::int32_t k = 0;
        cell_of(rule.position(item_id), grid, i, j, k);
        const std::int32_t cell_id = cell_number(grid, i, j, k);
        arrays.cell_of_item[item_id] = cell_id;
        (void)atomic_add(&arrays.cell_counts[cell_id], 1);
    }
};

struct PlaceItemInCell
{
    __host__ __device__ static void apply(std::size_t item_id, GridArrays arrays)
    {
        const std::int32_t cell_id = arrays.cell_of_item[item_id];
        if (cell_id < 0)
        {
            return;
        }
        const std::int32_t place =
            arrays.cell_first[cell_id] + atomic_add(&arrays.cell_counts[cell_id], 1);
        arrays.sorted_items[place] = static_cast<std::int32_t>(item_id);
    }
};

// --- the neighbors ------------------------------------------------------------------

// Visits the neighbors `home` is home of (scan_particle_particle_neighborhood of the original):
// counts them, and with `store` writes them in `pairs` from `first_pair`. Returns how many.
template <bool store, class Rule>
__host__ __device__ std::int32_t visit_neighbors(std::size_t home_id, const Rule &rule,
                                                 const GridArrays &arrays,
                                                 const NeighborGrid &grid, NeighborsPair *pairs,
                                                 std::int32_t first_pair)
{
    if (arrays.cell_of_item[home_id] < 0)
    {
        return 0; // not taking part
    }
    const Real3 home_position = rule.position(home_id);
    const auto steps =
        static_cast<std::int32_t>(ceil(rule.search_distance(home_id) / grid.cell_size));
    std::int32_t i = 0;
    std::int32_t j = 0;
    std::int32_t k = 0;
    cell_of(home_position, grid, i, j, k);

    std::int32_t found = 0;
    const std::int32_t last_k = clamped(k + steps, grid.cells_z - 1);
    const std::int32_t last_j = clamped(j + steps, grid.cells_y - 1);
    const std::int32_t last_i = clamped(i + steps, grid.cells_x - 1);
    for (std::int32_t near_k = clamped(k - steps, grid.cells_z - 1); near_k <= last_k; ++near_k)
    {
        for (std::int32_t near_j = clamped(j - steps, grid.cells_y - 1); near_j <= last_j; ++near_j)
        {
            for (std::int32_t near_i = clamped(i - steps, grid.cells_x - 1); near_i <= last_i;
                 ++near_i)
            {
                const std::int32_t cell_id = cell_number(grid, near_i, near_j, near_k);
                const std::int32_t first = arrays.cell_first[cell_id];
                const std::int32_t last = first + arrays.cell_counts[cell_id];
                for (std::int32_t place = first; place < last; ++place)
                {
                    const std::int32_t near_id = arrays.sorted_items[place];
                    const auto near_item = static_cast<std::size_t>(near_id);
                    if (!rule.is_home(home_id, near_item))
                    {
                        continue;
                    }
                    const Real3 between = home_position - rule.position(near_item);
                    if (!rule.is_close(home_id, near_item, dot_product(between)))
                    {
                        continue;
                    }
                    if constexpr (store)
                    {
                        NeighborsPair &pair = pairs[first_pair + found];
                        pair.home_id = static_cast<std::int32_t>(home_id);
                        pair.near_id = near_id;
                    }
                    ++found;
                }
            }
        }
    }
    return found;
}

struct CountNeighbors
{
    template <class Rule>
    __host__ __device__ static void apply(std::size_t item_id, Rule rule, GridArrays arrays,
                                          std::int32_t *pair_counts, NeighborGrid grid)
    {
        pair_counts[item_id] =
            visit_neighbors<false>(item_id, rule, arrays, grid, nullptr, 0);
    }
};

struct StoreNeighbors
{
    template <class Rule>
    __host__ __device__ static void apply(std::size_t item_id, Rule rule, GridArrays arrays,
                                          const std::int32_t *first_pair, NeighborsPair *pairs,
                                          NeighborGrid grid)
    {
        (void)visit_neighbors<true>(item_id, rule, arrays, grid, pairs, first_pair[item_id]);
    }
};

struct ResetNumberOfNeighbors
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag)
    {
        bag.get<Quantity::number_of_neighbors>()[particle_id] = 0;
    }
};

struct CountPair
{
    __host__ __device__ static void apply(std::size_t pair_id, DataBag bag)
    {
        const NeighborsPair neighbors = bag.get<Quantity::particle_neighbors>()[pair_id];
        std::int32_t *counts = bag.get<Quantity::number_of_neighbors>();
        (void)atomic_add(&counts[neighbors.home_id], 1);
        (void)atomic_add(&counts[neighbors.near_id], 1);
    }
};

// --- the bounds ---------------------------------------------------------------------

// The box of some particles; `any` is false for none
struct BoundsOrNone
{
    Real3 lower;
    Real3 upper;
    bool any;
};

struct BoundsOfParticle
{
    DataBag bag;

    __host__ __device__ BoundsOrNone operator()(std::size_t particle_id) const
    {
        BoundsOrNone bounds{};
        bounds.any = bag.is_active(particle_id);
        bounds.lower = bag.get<Quantity::particle_positions>()[particle_id];
        bounds.upper = bounds.lower;
        return bounds;
    }
};

struct JoinBounds
{
    __host__ __device__ BoundsOrNone operator()(const BoundsOrNone &a, const BoundsOrNone &b) const
    {
        if (!a.any)
        {
            return b;
        }
        if (!b.any)
        {
            return a;
        }
        BoundsOrNone joined{};
        joined.any = true;
        joined.lower.x = fmin(a.lower.x, b.lower.x);
        joined.lower.y = fmin(a.lower.y, b.lower.y);
        joined.lower.z = fmin(a.lower.z, b.lower.z);
        joined.upper.x = fmax(a.upper.x, b.upper.x);
        joined.upper.y = fmax(a.upper.y, b.upper.y);
        joined.upper.z = fmax(a.upper.z, b.upper.z);
        return joined;
    }
};
} // namespace

Real support_radius_factor(KernelType kernel_type)
{
    return kernel_type == KernelType::quintic ? Real(3) : Real(2);
}

std::optional<ParticleBounds> launch_active_particles_bounds(void **data_bag, RunMode run_mode,
                                                             std::size_t number_of_particles)
{
    BoundsOrNone none{};
    none.any = false;
    BoundsOrNone bounds = none;
    if (run_mode == RunMode::cpu)
    {
        for (std::size_t particle_id = 0; particle_id < number_of_particles; ++particle_id)
        {
            bounds = JoinBounds{}(bounds, BoundsOfParticle{DataBag{data_bag}}(particle_id));
        }
    }
    else if (number_of_particles > 0)
    {
        bounds =
            thrust::transform_reduce(thrust::device, thrust::counting_iterator<std::size_t>(0),
                                     thrust::counting_iterator<std::size_t>(number_of_particles),
                                     BoundsOfParticle{DataBag{data_bag}}, none, JoinBounds{});
        check_cuda_step(cudaGetLastError(), "bounds of the active particles");
    }
    if (!bounds.any)
    {
        return std::nullopt;
    }
    ParticleBounds result;
    result.lower = bounds.lower;
    result.upper = bounds.upper;
    return result;
}

void launch_reset_grid_cell_counts_step(const GridArrays &arrays, RunMode run_mode,
                                        std::size_t number_of_cells)
{
    launch_for_each_particle<ResetCellCount>("reset the grid", run_mode, number_of_cells,
                                             arrays.cell_counts);
}

template <class Rule>
void launch_count_items_per_cell_step(const Rule &rule, const GridArrays &arrays, RunMode run_mode,
                                      std::size_t number_of_items, const NeighborGrid &grid)
{
    launch_for_each_particle<CountItemInCell>("count the items per cell", run_mode,
                                              number_of_items, rule, arrays, grid);
}

void launch_place_items_in_cells_step(const GridArrays &arrays, RunMode run_mode,
                                      std::size_t number_of_items)
{
    launch_for_each_particle<PlaceItemInCell>("place the items in their cells", run_mode,
                                              number_of_items, arrays);
}

std::size_t launch_exclusive_scan(const std::int32_t *input, std::int32_t *output,
                                  std::size_t count, RunMode run_mode)
{
    if (count == 0)
    {
        return 0;
    }
    std::int32_t last_input = 0;
    std::int32_t last_output = 0;
    if (run_mode == RunMode::cpu)
    {
        std::exclusive_scan(input, input + count, output, std::int32_t{0});
        last_input = input[count - 1];
        last_output = output[count - 1];
    }
    else
    {
        thrust::exclusive_scan(thrust::device, input, input + count, output);
        check_cuda_step(cudaGetLastError(), "exclusive scan");
        check_cuda_step(cudaMemcpy(&last_input, input + (count - 1), sizeof(std::int32_t),
                                   cudaMemcpyDeviceToHost),
                        "exclusive scan");
        check_cuda_step(cudaMemcpy(&last_output, output + (count - 1), sizeof(std::int32_t),
                                   cudaMemcpyDeviceToHost),
                        "exclusive scan");
    }
    return static_cast<std::size_t>(last_output) + static_cast<std::size_t>(last_input);
}

template <class Rule>
void launch_count_neighbors_step(const Rule &rule, const GridArrays &arrays,
                                 std::int32_t *pair_counts, RunMode run_mode,
                                 std::size_t number_of_items, const NeighborGrid &grid)
{
    launch_for_each_particle<CountNeighbors>("count the neighbors", run_mode, number_of_items,
                                             rule, arrays, pair_counts, grid);
}

template <class Rule>
void launch_store_neighbors_step(const Rule &rule, const GridArrays &arrays,
                                 const std::int32_t *first_pair, NeighborsPair *pairs,
                                 RunMode run_mode, std::size_t number_of_items,
                                 const NeighborGrid &grid)
{
    launch_for_each_particle<StoreNeighbors>("store the neighbors", run_mode, number_of_items,
                                             rule, arrays, first_pair, pairs, grid);
}

// The rules the steps are made for
template void launch_count_items_per_cell_step<ParticleNeighborRule>(
    const ParticleNeighborRule &, const GridArrays &, RunMode, std::size_t, const NeighborGrid &);
template void launch_count_items_per_cell_step<PointDistanceRule>(const PointDistanceRule &,
                                                                  const GridArrays &, RunMode,
                                                                  std::size_t,
                                                                  const NeighborGrid &);
template void launch_count_neighbors_step<ParticleNeighborRule>(const ParticleNeighborRule &,
                                                                const GridArrays &,
                                                                std::int32_t *, RunMode,
                                                                std::size_t, const NeighborGrid &);
template void launch_count_neighbors_step<PointDistanceRule>(const PointDistanceRule &,
                                                             const GridArrays &, std::int32_t *,
                                                             RunMode, std::size_t,
                                                             const NeighborGrid &);
template void launch_store_neighbors_step<ParticleNeighborRule>(
    const ParticleNeighborRule &, const GridArrays &, const std::int32_t *, NeighborsPair *,
    RunMode, std::size_t, const NeighborGrid &);
template void launch_store_neighbors_step<PointDistanceRule>(
    const PointDistanceRule &, const GridArrays &, const std::int32_t *, NeighborsPair *, RunMode,
    std::size_t, const NeighborGrid &);

void launch_reset_number_of_neighbors_step(void **data_bag, RunMode run_mode,
                                           std::size_t number_of_particles)
{
    launch_for_each_particle<ResetNumberOfNeighbors>("reset the number of neighbors", run_mode,
                                                     number_of_particles, DataBag{data_bag});
}

void launch_count_neighbors_of_pairs_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_pairs)
{
    launch_for_each_particle<CountPair>("count the neighbors of each particle", run_mode,
                                        number_of_pairs, DataBag{data_bag});
}
