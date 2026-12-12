#include <solver/sph_density.h>

#include <kernels/sph_density.h>

#include <stdexcept>

void calculate_particle_densities(QuantitiesManager &quantities, RunMode run_mode,
                                  KernelType kernel_type, std::size_t number_of_pairs)
{
    for (const Quantity quantity : {
             Quantity::particle_positions,
             Quantity::particle_group_ids,
             Quantity::particle_is_active,
             Quantity::particle_group_smoothing_lengths,
             Quantity::particle_group_masses,
         })
    {
        quantities.require_on(quantity, run_mode, "density");
    }
    if (number_of_pairs > 0)
    {
        quantities.require_on(Quantity::particle_neighbors, run_mode, "density");
        if (number_of_pairs > quantities.get_scope_size(QuantityScope::particle_neighbors_data))
        {
            throw std::logic_error("density: more pairs than PARTICLE_NEIGHBORS holds");
        }
    }
    quantities.make_available_on(Quantity::sph_kernel_sum, run_mode);
    quantities.make_available_on(Quantity::particle_calculated_densities, run_mode);

    const std::size_t number_of_particles = quantities.get_scope_size(QuantityScope::particle_data);
    void **data_bag = quantities.get_data_bag(run_mode);
    launch_initialize_kernel_sum_step(data_bag, run_mode, number_of_particles, kernel_type);
    launch_add_kernel_sum_of_pairs_step(data_bag, run_mode, number_of_pairs, kernel_type);
    launch_calculate_density_step(data_bag, run_mode, number_of_particles);
}
