#pragma once

#include <cstddef>
#include <cstdint>
#include <data/kernel_type.h>
#include <data/math_operations.h>
#include <data/neighbors_pair.h>
#include <data/run_mode.h>
#include <kernels/data_bag.h>
#include <optional>

// The steps of the grid neighbor search, each for the CPU and the GPU from one implementation
// (see for_each_particle.cuh), based on neighbors_search_sph of the original
// ParticlesPlayground: a grid of cells, the items (particles, or any points) sorted by cell, then
// for each item the items of the cells around it.
//
// Which items are searched and which two are neighbors is said by a *rule*, passed to the steps
// by value:
//     bool takes_part(i)          false: the item has no neighbors and is nobody's neighbor
//     Real3 position(i)
//     Real search_distance(i)     how far around i the items i is home of can be
//     bool is_home(home, near)    whether `home` would store the pair: true for one of the two,
//                                 so each pair is found once (asked first: it is cheap)
//     bool is_close(home, near, squared_distance)
//                                 whether the two are neighbors
// ParticleNeighborRule is the rule of the SPH particles, PointDistanceRule the one of points
// closer than a radius. The order of the steps is in solver/neighbor_search.cpp.

// The grid of the search: cubic cells of `cell_size` from `origin`, cells_x x cells_y x cells_z
// of them. Cell (i, j, k) is number i + cells_x x (j + cells_y x k). A position outside the
// grid goes to the nearest cell.
struct NeighborGrid
{
    Real3 origin{0, 0, 0};
    Real cell_size{1};
    std::int32_t cells_x{1};
    std::int32_t cells_y{1};
    std::int32_t cells_z{1};
};

[[nodiscard]] inline std::size_t number_of_cells(const NeighborGrid &grid)
{
    return static_cast<std::size_t>(grid.cells_x) * static_cast<std::size_t>(grid.cells_y) *
           static_cast<std::size_t>(grid.cells_z);
}

// The box around the items of a search
struct ParticleBounds
{
    Real3 lower{0, 0, 0};
    Real3 upper{0, 0, 0};
};

// The SPH particles: the active ones, neighbors when closer than the mean smoothing length of
// the two x support_radius_factor(kernel). The home of a pair is the particle of larger
// smoothing length or, for the same one (within 0.1%), of lower index, as in the original.
class ParticleNeighborRule
{
  public:
    // `factor` is support_radius_factor(kernel)
    __host__ __device__ ParticleNeighborRule(DataBag bag, Real factor) : bag(bag), factor(factor)
    {
    }

    [[nodiscard]] __host__ __device__ bool takes_part(std::size_t particle_id) const
    {
        return bag.is_active(particle_id);
    }
    [[nodiscard]] __host__ __device__ Real3 position(std::size_t particle_id) const
    {
        return bag.get<Quantity::particle_positions>()[particle_id];
    }
    // The home is never smaller than its neighbors (0.1% at most), so they are all within
    // factor x its smoothing length
    [[nodiscard]] __host__ __device__ Real search_distance(std::size_t particle_id) const
    {
        return factor * bag.smoothing_length_of(particle_id) * static_cast<Real>(1.001);
    }
    [[nodiscard]] __host__ __device__ bool is_home(std::size_t home_id, std::size_t near_id) const
    {
        const Real home_h = bag.smoothing_length_of(home_id);
        const Real difference = (home_h - bag.smoothing_length_of(near_id)) / home_h;
        return (difference < static_cast<Real>(1e-3) && difference > static_cast<Real>(-1e-3))
                   ? home_id < near_id
                   : difference > 0;
    }
    [[nodiscard]] __host__ __device__ bool is_close(std::size_t home_id, std::size_t near_id,
                                                    Real squared_distance) const
    {
        const Real reach = (bag.smoothing_length_of(home_id) + bag.smoothing_length_of(near_id)) *
                           static_cast<Real>(0.5) * factor;
        return squared_distance < reach * reach;
    }

  private:
    DataBag bag;
    Real factor;
};

// Points that are neighbors when not farther than `radius` from each other; the home of a pair
// is the point of lower index
class PointDistanceRule
{
  public:
    // `points` are on the side of the run mode
    __host__ __device__ PointDistanceRule(const Real3 *points, Real radius)
        : points(points), radius(radius)
    {
    }

    [[nodiscard]] static __host__ __device__ bool takes_part(std::size_t /*point_id*/)
    {
        return true;
    }
    [[nodiscard]] __host__ __device__ Real3 position(std::size_t point_id) const
    {
        return points[point_id];
    }
    [[nodiscard]] __host__ __device__ Real search_distance(std::size_t /*point_id*/) const
    {
        return radius;
    }
    [[nodiscard]] static __host__ __device__ bool is_home(std::size_t home_id, std::size_t near_id)
    {
        return home_id < near_id;
    }
    [[nodiscard]] __host__ __device__ bool
    is_close(std::size_t /*home_id*/, std::size_t /*near_id*/, Real squared_distance) const
    {
        return squared_distance <= radius * radius;
    }

  private:
    const Real3 *points;
    Real radius;
};

// The arrays of the grid of a search, on the side of the run mode
struct GridArrays
{
    std::int32_t *cell_of_item; // per item: its cell, -1 if it does not take part
    std::int32_t *sorted_items; // per item: the items taking part, sorted by cell
    std::int32_t *cell_counts;  // per cell: its number of items
    std::int32_t *cell_first;   // per cell: where they start in sorted_items
};

// The reach of the kernel, in smoothing lengths: two particles of smoothing lengths h1 and h2
// are neighbors when closer than (h1 + h2) / 2 x support_radius_factor(kernel), as in the
// original (Wendland: 2 h; quintic: 3 h, for the mean h of the two).
[[nodiscard]] Real support_radius_factor(KernelType kernel_type);

// The box of the active particles (PARTICLE_IS_ACTIVE), none without any
[[nodiscard]] std::optional<ParticleBounds>
launch_active_particles_bounds(void **data_bag, RunMode run_mode, std::size_t number_of_particles);

// cell_counts = 0 for each of the `number_of_cells` cells
void launch_reset_grid_cell_counts_step(const GridArrays &arrays, RunMode run_mode,
                                        std::size_t number_of_cells);

// cell_of_item = the cell of each item taking part (-1 for the others), and cell_counts += 1
// for it. (Instantiated for ParticleNeighborRule and PointDistanceRule, like the next steps.)
template <class Rule>
void launch_count_items_per_cell_step(const Rule &rule, const GridArrays &arrays, RunMode run_mode,
                                      std::size_t number_of_items, const NeighborGrid &grid);

// sorted_items: each item taking part at cell_first of its cell plus the items already placed
// in it (counted again in cell_counts, which must be 0 before, and ends as after the count)
void launch_place_items_in_cells_step(const GridArrays &arrays, RunMode run_mode,
                                      std::size_t number_of_items);

// `output[i]` = input[0] + ... + input[i - 1] (an exclusive scan: thrust on the GPU); returns
// the sum of all the inputs. Both arrays are on the side of the run mode.
[[nodiscard]] std::size_t launch_exclusive_scan(const std::int32_t *input, std::int32_t *output,
                                                std::size_t count, RunMode run_mode);

// pair_counts = the number of pairs each item is home of
template <class Rule>
void launch_count_neighbors_step(const Rule &rule, const GridArrays &arrays,
                                 std::int32_t *pair_counts, RunMode run_mode,
                                 std::size_t number_of_items, const NeighborGrid &grid);

// pairs: those of each item from first_pair of it (the exclusive scan of pair_counts)
template <class Rule>
void launch_store_neighbors_step(const Rule &rule, const GridArrays &arrays,
                                 const std::int32_t *first_pair, NeighborsPair *pairs,
                                 RunMode run_mode, std::size_t number_of_items,
                                 const NeighborGrid &grid);

// NUMBER_OF_NEIGHBORS = 0 for every particle
void launch_reset_number_of_neighbors_step(void **data_bag, RunMode run_mode,
                                           std::size_t number_of_particles);

// NUMBER_OF_NEIGHBORS += 1 for both particles of each of the first `number_of_pairs` pairs of
// PARTICLE_NEIGHBORS
void launch_count_neighbors_of_pairs_step(void **data_bag, RunMode run_mode,
                                          std::size_t number_of_pairs);
