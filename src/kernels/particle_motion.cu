#include <kernels/particle_motion.h>

#include <data/quantities.h>
#include <kernels/for_each_particle.cuh>

#include <algorithm>
#include <cmath>
#include <thrust/execution_policy.h>
#include <thrust/iterator/counting_iterator.h>
#include <thrust/functional.h>
#include <thrust/transform_reduce.h>

namespace
{
// A quantity in the data bag
template <class T> __host__ __device__ T *quantity_in(void **data_bag, Quantity quantity)
{
    return static_cast<T *>(data_bag[index_of(quantity)]);
}

// A removed particle (it left the domain) does not move any more
__host__ __device__ bool is_active(void **data_bag, std::size_t particle)
{
    return quantity_in<bool>(data_bag, Quantity::particle_is_active)[particle];
}

struct UpdateVelocityWithGravity
{
    __host__ __device__ static void apply(std::size_t particle, void **data_bag, Real timestep,
                                          Real3 gravity)
    {
        if (!is_active(data_bag, particle))
        {
            return;
        }
        Real3 *velocities = quantity_in<Real3>(data_bag, Quantity::particle_velocities);
        velocities[particle] = velocities[particle] + (gravity * timestep);
    }
};

struct UpdatePosition
{
    __host__ __device__ static void apply(std::size_t particle, void **data_bag, Real timestep)
    {
        if (!is_active(data_bag, particle))
        {
            return;
        }
        Real3 *positions = quantity_in<Real3>(data_bag, Quantity::particle_positions);
        const Real3 *velocities = quantity_in<Real3>(data_bag, Quantity::particle_velocities);
        positions[particle] = positions[particle] + (velocities[particle] * timestep);
    }
};

struct DeactivateOutsideDomain
{
    __host__ __device__ static void apply(std::size_t particle, void **data_bag, Real3 lower,
                                          Real3 upper)
    {
        bool *active = quantity_in<bool>(data_bag, Quantity::particle_is_active);
        if (!active[particle])
        {
            return;
        }
        const Real3 &position =
            quantity_in<Real3>(data_bag, Quantity::particle_positions)[particle];
        const bool inside = position.x >= lower.x && position.x <= upper.x &&
                            position.y >= lower.y && position.y <= upper.y &&
                            position.z >= lower.z && position.z <= upper.z;
        if (!inside)
        {
            active[particle] = false;
        }
    }
};

// The speed of a particle, 0 for a removed one
struct SpeedOf
{
    void **data_bag;

    __host__ __device__ Real operator()(std::size_t particle) const
    {
        if (!is_active(data_bag, particle))
        {
            return 0;
        }
        return norm(quantity_in<Real3>(data_bag, Quantity::particle_velocities)[particle]);
    }
};
} // namespace

void launch_update_velocities_with_gravity_step(void **data_bag, RunMode run_mode,
                                                std::size_t number_of_particles, Real timestep,
                                                const Real3 &gravity)
{
    launch_for_each_particle<UpdateVelocityWithGravity>(
        "update velocities with gravity", run_mode, number_of_particles, data_bag, timestep,
        gravity);
}

void launch_update_positions_step(void **data_bag, RunMode run_mode,
                                  std::size_t number_of_particles, Real timestep)
{
    launch_for_each_particle<UpdatePosition>("update positions", run_mode, number_of_particles,
                                             data_bag, timestep);
}

void launch_deactivate_particles_outside_domain_step(void **data_bag, RunMode run_mode,
                                                     std::size_t number_of_particles,
                                                     const Real3 &lower_bounds,
                                                     const Real3 &upper_bounds)
{
    launch_for_each_particle<DeactivateOutsideDomain>("deactivate particles outside the domain",
                                                      run_mode, number_of_particles, data_bag,
                                                      lower_bounds, upper_bounds);
}

Real launch_maximum_speed(void **data_bag, RunMode run_mode, std::size_t number_of_particles)
{
    if (number_of_particles == 0)
    {
        return 0;
    }
    if (run_mode == RunMode::cpu)
    {
        Real maximum = 0;
        for (std::size_t particle = 0; particle < number_of_particles; ++particle)
        {
            maximum = std::max(maximum, SpeedOf{data_bag}(particle));
        }
        return maximum;
    }
    // A parallel reduction on the GPU (thrust comes with CUDA)
    const Real maximum = thrust::transform_reduce(
        thrust::device, thrust::counting_iterator<std::size_t>(0),
        thrust::counting_iterator<std::size_t>(number_of_particles), SpeedOf{data_bag}, Real(0),
        thrust::maximum<Real>());
    check_cuda_step(cudaGetLastError(), "maximum speed");
    return maximum;
}
