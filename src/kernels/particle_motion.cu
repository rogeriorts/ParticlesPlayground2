#include <kernels/particle_motion.h>

#include <kernels/data_bag.h>
#include <kernels/for_each_particle.cuh>

#include <algorithm>
#include <cmath>
#include <thrust/execution_policy.h>
#include <thrust/iterator/counting_iterator.h>
#include <thrust/functional.h>
#include <thrust/transform_reduce.h>

namespace
{
// A removed particle (it left the domain) does not move any more
struct UpdateVelocityWithGravity
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag, Real timestep,
                                          Real3 gravity)
    {
        if (!bag.is_active(particle_id))
        {
            return;
        }
        Real3 *velocities = bag.get<Quantity::particle_velocities>();
        velocities[particle_id] = velocities[particle_id] + (gravity * timestep);
    }
};

struct UpdatePosition
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag, Real timestep)
    {
        if (!bag.is_active(particle_id))
        {
            return;
        }
        Real3 *positions = bag.get<Quantity::particle_positions>();
        const Real3 *velocities = bag.get<Quantity::particle_velocities>();
        positions[particle_id] = positions[particle_id] + (velocities[particle_id] * timestep);
    }
};

struct DeactivateOutsideDomain
{
    __host__ __device__ static void apply(std::size_t particle_id, DataBag bag, Real3 lower,
                                          Real3 upper)
    {
        bool *active = bag.get<Quantity::particle_is_active>();
        if (!active[particle_id])
        {
            return;
        }
        const Real3 &position = bag.get<Quantity::particle_positions>()[particle_id];
        const bool inside = position.x >= lower.x && position.x <= upper.x &&
                            position.y >= lower.y && position.y <= upper.y &&
                            position.z >= lower.z && position.z <= upper.z;
        if (!inside)
        {
            active[particle_id] = false;
        }
    }
};

// The speed of a particle, 0 for a removed one
struct SpeedOf
{
    DataBag bag;

    __host__ __device__ Real operator()(std::size_t particle_id) const
    {
        if (!bag.is_active(particle_id))
        {
            return 0;
        }
        return norm(bag.get<Quantity::particle_velocities>()[particle_id]);
    }
};
} // namespace

void launch_update_velocities_with_gravity_step(void **data_bag, RunMode run_mode,
                                                std::size_t number_of_particles, Real timestep,
                                                const Real3 &gravity)
{
    launch_for_each_particle<UpdateVelocityWithGravity>("update velocities with gravity", run_mode,
                                                        number_of_particles, DataBag{data_bag},
                                                        timestep, gravity);
}

void launch_update_positions_step(void **data_bag, RunMode run_mode,
                                  std::size_t number_of_particles, Real timestep)
{
    launch_for_each_particle<UpdatePosition>("update positions", run_mode, number_of_particles,
                                             DataBag{data_bag}, timestep);
}

void launch_deactivate_particles_outside_domain_step(void **data_bag, RunMode run_mode,
                                                     std::size_t number_of_particles,
                                                     const Real3 &lower_bounds,
                                                     const Real3 &upper_bounds)
{
    launch_for_each_particle<DeactivateOutsideDomain>(
        "deactivate particles outside the domain", run_mode, number_of_particles, DataBag{data_bag},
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
        for (std::size_t particle_id = 0; particle_id < number_of_particles; ++particle_id)
        {
            maximum = std::max(maximum, SpeedOf{DataBag{data_bag}}(particle_id));
        }
        return maximum;
    }
    // A parallel reduction on the GPU (thrust comes with CUDA)
    const Real maximum =
        thrust::transform_reduce(thrust::device, thrust::counting_iterator<std::size_t>(0),
                                 thrust::counting_iterator<std::size_t>(number_of_particles),
                                 SpeedOf{DataBag{data_bag}}, Real(0), thrust::maximum<Real>());
    check_cuda_step(cudaGetLastError(), "maximum speed");
    return maximum;
}
