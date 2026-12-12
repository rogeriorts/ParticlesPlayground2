#include <solver/neighbor_grid.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace
{
// The number of cells along an axis of length `extent`
double cells_along(Real extent, Real cell_size)
{
    return std::floor(static_cast<double>(extent) / static_cast<double>(cell_size)) + 1.0;
}
} // namespace

NeighborGrid make_neighbor_grid(const ParticleBounds &bounds, Real largest_reach,
                                std::size_t number_of_items)
{
    if (!(largest_reach > 0) || !std::isfinite(largest_reach))
    {
        throw std::invalid_argument("neighbor search: the reach must be greater than 0");
    }
    const Real3 extent = bounds.upper - bounds.lower;
    const double most_cells =
        static_cast<double>(std::max(minimum_grid_cells, cells_per_item * number_of_items));
    Real cell_size = largest_reach;
    double total = 0;
    for (int attempt = 0; attempt < 64; ++attempt)
    {
        total = cells_along(extent.x, cell_size) * cells_along(extent.y, cell_size) *
                cells_along(extent.z, cell_size);
        if (total <= most_cells)
        {
            break;
        }
        // Larger cells, so about most_cells of them (a little larger, against rounding)
        cell_size *= static_cast<Real>(std::cbrt(total / most_cells) * 1.01);
    }
    if (!(total <= most_cells) || !std::isfinite(total))
    {
        throw std::runtime_error("neighbor search: the items are too far apart for a grid");
    }
    NeighborGrid grid;
    grid.origin = bounds.lower;
    grid.cell_size = cell_size;
    grid.cells_x = static_cast<std::int32_t>(cells_along(extent.x, cell_size));
    grid.cells_y = static_cast<std::int32_t>(cells_along(extent.y, cell_size));
    grid.cells_z = static_cast<std::int32_t>(cells_along(extent.z, cell_size));
    return grid;
}
