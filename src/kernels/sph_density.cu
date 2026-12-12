#include <kernels/sph_density.h>

#include <kernels/data_bag.h>
#include <kernels/for_each_particle.cuh>
#include <kernels/sph_kernel_function.h>

namespace
{
struct InitializeKernelSum
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag,
                                          KernelType kernel_type)
    {
        bag.get<Quantity::sph_kernel_sum>()[particle_id] =
            bag.is_active(particle_id)
                ? calculate_kernel(Real(0), bag.smoothing_length_of(particle_id), kernel_type)
                : Real(0);
    }
};

struct AddKernelOfPair
{
    __host__ __device__ static void apply(std::size_t pair_id, DataBag bag, KernelType kernel_type)
    {
        const NeighborsPair neighbors = bag.get<Quantity::particle_neighbors>()[pair_id];
        const Real kernel = calculate_kernel(bag.distance(neighbors),
                                             bag.mean_smoothing_length(neighbors), kernel_type);
        Real *kernel_sum = bag.get<Quantity::sph_kernel_sum>();
        (void)atomic_add(&kernel_sum[neighbors.home_id], kernel);
        (void)atomic_add(&kernel_sum[neighbors.near_id], kernel);
    }
};

struct CalculateDensity
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag)
    {
        // A removed particle has a kernel sum of 0, so a density of 0
        bag.get<Quantity::particle_calculated_densities>()[particle_id] =
            bag.get<Quantity::sph_kernel_sum>()[particle_id] * bag.mass_of(particle_id);
    }
};
} // namespace

void launch_initialize_kernel_sum_step(void **data_bag, RunMode run_mode,
                                       std::size_t number_of_particles, KernelType kernel_type)
{
    launch_for_each_particle<InitializeKernelSum>(
        "initialize the kernel sum", run_mode, number_of_particles, DataBag{data_bag}, kernel_type);
}

void launch_add_kernel_sum_of_pairs_step(void **data_bag, RunMode run_mode,
                                         std::size_t number_of_pairs, KernelType kernel_type)
{
    launch_for_each_particle<AddKernelOfPair>("add the kernel of the neighbors", run_mode,
                                              number_of_pairs, DataBag{data_bag}, kernel_type);
}

void launch_calculate_density_step(void **data_bag, RunMode run_mode,
                                   std::size_t number_of_particles)
{
    launch_for_each_particle<CalculateDensity>("calculate the density", run_mode,
                                               number_of_particles, DataBag{data_bag});
}
