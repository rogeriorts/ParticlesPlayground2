#include <solver/neighbor_search.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace
{
constexpr auto largest_index = static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max());

// The number of cells along an axis of length `extent`
double cells_along(Real extent, Real cell_size)
{
    return std::floor(static_cast<double>(extent) / static_cast<double>(cell_size)) + 1.0;
}

void require_on(const QuantitiesManager &quantities, Quantity quantity, RunMode run_mode)
{
    if (!quantities.is_enabled(quantity) || !quantities.is_on(quantity, run_mode))
    {
        throw std::logic_error("neighbor search: " + std::string(name_of(quantity)) +
                               " is not on the " + (run_mode == RunMode::cpu ? "CPU" : "GPU"));
    }
}

// Makes a quantity of the search be on that side: enabled there (zeros) if it is not enabled,
// or copied there
void enable_on(QuantitiesManager &quantities, Quantity quantity, RunMode run_mode)
{
    if (!quantities.is_enabled(quantity))
    {
        if (info_of(quantity).data_type == QuantityDataType::neighbors_pair)
        {
            quantities.enable_quantity<NeighborsPair>(quantity, run_mode);
        }
        else
        {
            quantities.enable_quantity<std::int32_t>(quantity, run_mode);
        }
    }
    else if (!quantities.is_on(quantity, run_mode))
    {
        if (run_mode == RunMode::gpu)
        {
            quantities.copy_quantity_to_gpu(quantity);
        }
        else
        {
            quantities.copy_quantity_to_cpu(quantity);
        }
    }
}

// The largest smoothing length of the groups (from the CPU copy, made if there is none)
Real largest_smoothing_length(QuantitiesManager &quantities)
{
    const std::size_t groups = quantities.get_scope_size(QuantityScope::particle_group_data);
    if (!quantities.is_on(Quantity::particle_group_smoothing_lengths, RunMode::cpu))
    {
        quantities.copy_quantity_to_cpu(Quantity::particle_group_smoothing_lengths);
    }
    const Real *lengths =
        quantities.get_quantity<Real>(Quantity::particle_group_smoothing_lengths, RunMode::cpu);
    Real largest = 0;
    for (std::size_t group = 0; group < groups; ++group)
    {
        largest = std::max(largest, lengths[group]); // NOLINT: an array of the quantities
    }
    return largest;
}
} // namespace

NeighborGrid make_neighbor_grid(const ParticleBounds &bounds, Real largest_reach,
                                std::size_t number_of_particles)
{
    if (!(largest_reach > 0) || !std::isfinite(largest_reach))
    {
        throw std::invalid_argument(
            "neighbor search: the reach of the kernel must be greater than 0");
    }
    const Real3 extent = bounds.upper - bounds.lower;
    const double most_cells =
        static_cast<double>(std::max(minimum_grid_cells, cells_per_particle * number_of_particles));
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
        throw std::runtime_error("neighbor search: the particles are too far apart for a grid");
    }
    NeighborGrid grid;
    grid.origin = bounds.lower;
    grid.cell_size = cell_size;
    grid.cells_x = static_cast<std::int32_t>(cells_along(extent.x, cell_size));
    grid.cells_y = static_cast<std::int32_t>(cells_along(extent.y, cell_size));
    grid.cells_z = static_cast<std::int32_t>(cells_along(extent.z, cell_size));
    return grid;
}

NeighborSearchSummary search_particle_neighbors(QuantitiesManager &quantities, RunMode run_mode,
                                                KernelType kernel_type)
{
    for (const Quantity quantity : {
             Quantity::particle_positions,
             Quantity::particle_group_ids,
             Quantity::particle_is_active,
             Quantity::particle_group_smoothing_lengths,
         })
    {
        require_on(quantities, quantity, run_mode);
    }
    const std::size_t number_of_particles = quantities.get_scope_size(QuantityScope::particle_data);
    if (number_of_particles > largest_index)
    {
        throw std::runtime_error("neighbor search: there can be at most 2147483647 particles");
    }
    for (const Quantity quantity : {
             Quantity::number_of_neighbors,
             Quantity::particle_neighbors_count,
             Quantity::index_of_first_particle_neighbor,
             Quantity::particle_cell_index,
             Quantity::grid_to_particle_mapper,
             Quantity::grid_cell_particle_counts,
             Quantity::grid_cell_first_particle,
             Quantity::particle_neighbors,
         })
    {
        enable_on(quantities, quantity, run_mode);
    }

    NeighborSearchSummary summary;
    void **data_bag = quantities.get_data_bag(run_mode);
    launch_reset_number_of_neighbors_step(data_bag, run_mode, number_of_particles);
    const std::optional<ParticleBounds> bounds =
        launch_active_particles_bounds(data_bag, run_mode, number_of_particles);
    if (!bounds.has_value())
    {
        return summary; // no active particle: no neighbors
    }

    // 1. the grid, and the active particles sorted by cell
    const Real largest_reach =
        support_radius_factor(kernel_type) * largest_smoothing_length(quantities);
    summary.grid = make_neighbor_grid(*bounds, largest_reach, number_of_particles);
    const std::size_t cells = number_of_cells(summary.grid);
    if (cells > quantities.get_scope_size(QuantityScope::grid_data))
    {
        quantities.resize_scope(QuantityScope::grid_data, cells);
        data_bag = quantities.get_data_bag(run_mode); // the new addresses
    }
    launch_reset_grid_cell_counts_step(data_bag, run_mode, cells);
    launch_count_particles_per_cell_step(data_bag, run_mode, number_of_particles, summary.grid);
    summary.number_of_active = launch_exclusive_scan(
        quantities.get_quantity<std::int32_t>(Quantity::grid_cell_particle_counts, run_mode),
        quantities.get_quantity<std::int32_t>(Quantity::grid_cell_first_particle, run_mode), cells,
        run_mode);
    launch_reset_grid_cell_counts_step(data_bag, run_mode, cells);
    launch_place_particles_in_cells_step(data_bag, run_mode, number_of_particles);

    // 2. the pairs: counted per home particle, room made, then stored
    launch_count_particle_neighbors_step(data_bag, run_mode, number_of_particles, summary.grid,
                                         kernel_type);
    summary.number_of_pairs = launch_exclusive_scan(
        quantities.get_quantity<std::int32_t>(Quantity::particle_neighbors_count, run_mode),
        quantities.get_quantity<std::int32_t>(Quantity::index_of_first_particle_neighbor, run_mode),
        number_of_particles, run_mode);
    if (summary.number_of_pairs > largest_index)
    {
        throw std::runtime_error("neighbor search: more than 2147483647 pairs of neighbors");
    }
    if (summary.number_of_pairs > quantities.get_scope_size(QuantityScope::particle_neighbors_data))
    {
        quantities.resize_scope(QuantityScope::particle_neighbors_data, summary.number_of_pairs);
        data_bag = quantities.get_data_bag(run_mode);
    }
    launch_store_particle_neighbors_step(data_bag, run_mode, number_of_particles, summary.grid,
                                         kernel_type);

    // 3. the neighbors of each particle
    launch_count_neighbors_of_pairs_step(data_bag, run_mode, summary.number_of_pairs);
    return summary;
}
