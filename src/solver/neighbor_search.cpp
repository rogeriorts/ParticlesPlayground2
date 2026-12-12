#include <solver/neighbor_search.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace
{
constexpr auto largest_index = static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max());

// The largest smoothing length of the groups, from the CPU copy
Real largest_smoothing_length(QuantitiesManager &quantities)
{
    const std::size_t groups = quantities.get_scope_size(QuantityScope::particle_group_data);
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

void prepare_neighbor_search(QuantitiesManager &quantities, RunMode run_mode)
{
    for (const Quantity quantity : {
             Quantity::particle_positions,
             Quantity::particle_group_ids,
             Quantity::particle_is_active,
             Quantity::particle_group_smoothing_lengths,
         })
    {
        quantities.require_on(quantity, run_mode, "neighbor search");
    }
    // the grid is sized from them on the CPU
    quantities.require_on(Quantity::particle_group_smoothing_lengths, RunMode::cpu,
                          "neighbor search");
    if (quantities.get_scope_size(QuantityScope::particle_data) > largest_index)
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
        quantities.make_available_on(quantity, run_mode);
    }
}

NeighborSearchSummary search_particle_neighbors(QuantitiesManager &quantities, RunMode run_mode,
                                                KernelType kernel_type)
{
    const std::size_t number_of_particles = quantities.get_scope_size(QuantityScope::particle_data);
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
    const ParticleNeighborRule rule{DataBag{data_bag}, support_radius_factor(kernel_type)};
    const auto arrays_of = [&quantities, run_mode]
    {
        return GridArrays{
            quantities.get_quantity<std::int32_t>(Quantity::particle_cell_index, run_mode),
            quantities.get_quantity<std::int32_t>(Quantity::grid_to_particle_mapper, run_mode),
            quantities.get_quantity<std::int32_t>(Quantity::grid_cell_particle_counts, run_mode),
            quantities.get_quantity<std::int32_t>(Quantity::grid_cell_first_particle, run_mode),
        };
    };
    const GridArrays arrays = arrays_of();
    launch_reset_grid_cell_counts_step(arrays, run_mode, cells);
    launch_count_items_per_cell_step(rule, arrays, run_mode, number_of_particles, summary.grid);
    summary.number_of_active =
        launch_exclusive_scan(arrays.cell_counts, arrays.cell_first, cells, run_mode);
    launch_reset_grid_cell_counts_step(arrays, run_mode, cells);
    launch_place_items_in_cells_step(arrays, run_mode, number_of_particles);

    // 2. the pairs: counted per home particle, room made, then stored
    auto *pair_counts =
        quantities.get_quantity<std::int32_t>(Quantity::particle_neighbors_count, run_mode);
    auto *first_pair =
        quantities.get_quantity<std::int32_t>(Quantity::index_of_first_particle_neighbor, run_mode);
    launch_count_neighbors_step(rule, arrays, pair_counts, run_mode, number_of_particles,
                                summary.grid);
    summary.number_of_pairs =
        launch_exclusive_scan(pair_counts, first_pair, number_of_particles, run_mode);
    if (summary.number_of_pairs > largest_index)
    {
        throw std::runtime_error("neighbor search: more than 2147483647 pairs of neighbors");
    }
    if (summary.number_of_pairs > quantities.get_scope_size(QuantityScope::particle_neighbors_data))
    {
        quantities.resize_scope(QuantityScope::particle_neighbors_data, summary.number_of_pairs);
        data_bag = quantities.get_data_bag(run_mode);
    }
    launch_store_neighbors_step(
        ParticleNeighborRule{DataBag{data_bag}, support_radius_factor(kernel_type)}, arrays_of(),
        first_pair, quantities.get_quantity<NeighborsPair>(Quantity::particle_neighbors, run_mode),
        run_mode, number_of_particles, summary.grid);

    // 3. the neighbors of each particle
    launch_count_neighbors_of_pairs_step(data_bag, run_mode, summary.number_of_pairs);
    return summary;
}
