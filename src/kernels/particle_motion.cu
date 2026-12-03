#include <kernels/particle_motion.h>

#include <data/quantities.h>
#include <kernels/for_each_particle.cuh>

#include <algorithm>
#include <cmath>
#include <thrust/execution_policy.h>
#include <thrust/functional.h>
#include <thrust/transform_reduce.h>

namespace
{
// A quantity in the data bag
template <class T> __host__ __device__ T *quantity_in(void **data_bag, Quantity quantity)
{
    return static_cast<T *>(data_bag[index_of(quantity)]);
}

struct UpdateVelocityWithGravity
{
    __host__ __device__ static void apply(std::size_t particle, void **data_bag, Real timestep,
                                          Real3 gravity)
    {
        Real3 *velocities = quantity_in<Real3>(data_bag, Quantity::particle_velocities);
        velocities[particle] = velocities[particle] + (gravity * timestep);
    }
};

struct UpdatePosition
{
    __host__ __device__ static void apply(std::size_t particle, void **data_bag, Real timestep)
    {
        Real3 *positions = quantity_in<Real3>(data_bag, Quantity::particle_positions);
        const Real3 *velocities = quantity_in<Real3>(data_bag, Quantity::particle_velocities);
        positions[particle] = positions[particle] + (velocities[particle] * timestep);
    }
};

struct SpeedOf
{
    __host__ __device__ Real operator()(const Real3 &velocity) const
    {
        return norm(velocity);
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

Real launch_maximum_speed(const Real3 *velocities, RunMode run_mode,
                          std::size_t number_of_particles)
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
            maximum = std::max(maximum, SpeedOf{}(velocities[particle]));
        }
        return maximum;
    }
    // A parallel reduction on the GPU (thrust comes with CUDA)
    const Real maximum = thrust::transform_reduce(
        thrust::device, velocities, velocities + number_of_particles, SpeedOf{}, Real(0),
        thrust::maximum<Real>());
    check_cuda_step(cudaGetLastError(), "maximum speed");
    return maximum;
}
