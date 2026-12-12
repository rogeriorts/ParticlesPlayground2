#include <solver/vertex_search.h>

#include <solver/neighbor_grid.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace
{
constexpr auto largest_index = static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max());

ParticleBounds bounds_of(const std::vector<Real3> &points)
{
    ParticleBounds bounds{points.front(), points.front()};
    for (const Real3 &point : points)
    {
        bounds.lower = {
            std::min(bounds.lower.x, point.x),
            std::min(bounds.lower.y, point.y),
            std::min(bounds.lower.z, point.z),
        };
        bounds.upper = {
            std::max(bounds.upper.x, point.x),
            std::max(bounds.upper.y, point.y),
            std::max(bounds.upper.z, point.z),
        };
    }
    return bounds;
}
} // namespace

std::vector<NeighborsPair> search_points_within(const std::vector<Real3> &points, Real radius)
{
    if (points.empty())
    {
        return {};
    }
    if (points.size() > largest_index)
    {
        throw std::runtime_error("vertex search: there can be at most 2147483647 points");
    }
    const std::size_t count = points.size();
    const NeighborGrid grid = make_neighbor_grid(bounds_of(points), radius, count);
    const std::size_t cells = number_of_cells(grid);
    const PointDistanceRule rule{points.data(), radius};

    std::vector<std::int32_t> cell_of_item(count); // per point: its cell
    std::vector<std::int32_t> sorted_items(count); // the points, cell after cell
    std::vector<std::int32_t> cell_counts(cells);  // per cell: its number of points
    std::vector<std::int32_t> cell_first(cells);   // per cell: where they start
    const GridArrays arrays{
        cell_of_item.data(),
        sorted_items.data(),
        cell_counts.data(),
        cell_first.data(),
    };

    // 1. the points sorted by cell: counted per cell, where each cell starts, then each point
    // placed (the counts, from 0 again, say the next free place of each cell)
    launch_count_items_per_cell_step(rule, arrays, RunMode::cpu, count, grid);
    (void)launch_exclusive_scan(cell_counts.data(), cell_first.data(), cells, RunMode::cpu);
    std::fill(cell_counts.begin(), cell_counts.end(), 0);
    launch_place_items_in_cells_step(arrays, RunMode::cpu, count);

    // 2. the pairs: counted per home point, where those of each point start, then stored
    std::vector<std::int32_t> pair_counts(count);
    std::vector<std::int32_t> first_pair(count);
    launch_count_neighbors_step(rule, arrays, pair_counts.data(), RunMode::cpu, count, grid);
    const std::size_t number_of_pairs =
        launch_exclusive_scan(pair_counts.data(), first_pair.data(), count, RunMode::cpu);
    if (number_of_pairs > largest_index)
    {
        throw std::runtime_error("vertex search: more than 2147483647 pairs of points");
    }
    std::vector<NeighborsPair> pairs(number_of_pairs);
    launch_store_neighbors_step(rule, arrays, first_pair.data(), pairs.data(), RunMode::cpu, count,
                                grid);
    return pairs;
}
