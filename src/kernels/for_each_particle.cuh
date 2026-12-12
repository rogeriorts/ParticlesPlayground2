#pragma once

// Runs one step on every particle, on the CPU or on the GPU, from ONE implementation of the
// step. It plays the part of LAUNCH_SOLUTION_STEP of the original ParticlesPlayground, where
// each step had a __host__ __device__ core, a __global__ kernel and a _cpu loop written by
// hand: here a step is a struct with
//
//     __host__ __device__ static void apply(std::size_t particle_id, <arguments>...);
//
// and launch_for_each_particle<Step>(run_mode, number_of_particles, arguments...) calls it for
// every particle, in a CUDA kernel (one thread per particle) or in a loop on the CPU. The
// arguments are copied to the GPU by value, so pass pointers that live on the side of the run
// mode (the data bag of QuantitiesManager::get_data_bag(run_mode), for example).
// Only for .cu files (compiled by nvcc).

#include <cstddef>
#include <cuda_runtime.h>
#include <data/run_mode.h>
#include <stdexcept>
#include <string>

inline constexpr unsigned int threads_per_block = 256;

// Throws std::runtime_error with CUDA's message
inline void check_cuda_step(cudaError_t error, const char *step_name)
{
    if (error != cudaSuccess)
    {
        throw std::runtime_error(std::string("GPU step ") + step_name + ": " +
                                 cudaGetErrorString(error));
    }
}

template <class Step, class... Arguments>
__global__ void for_each_particle_kernel(std::size_t number_of_particles, Arguments... arguments)
{
    const std::size_t particle_id =
        (static_cast<std::size_t>(blockIdx.x) * blockDim.x) + threadIdx.x;
    if (particle_id < number_of_particles)
    {
        Step::apply(particle_id, arguments...);
    }
}

template <class Step, class... Arguments>
void launch_for_each_particle(const char *step_name, RunMode run_mode,
                              std::size_t number_of_particles, Arguments... arguments)
{
    if (number_of_particles == 0)
    {
        return;
    }
    if (run_mode == RunMode::cpu)
    {
        for (std::size_t particle_id = 0; particle_id < number_of_particles; ++particle_id)
        {
            Step::apply(particle_id, arguments...);
        }
        return;
    }
    const auto blocks = static_cast<unsigned int>((number_of_particles + threads_per_block - 1) /
                                                  threads_per_block);
    for_each_particle_kernel<Step>
        <<<blocks, threads_per_block>>>(number_of_particles, arguments...);
    check_cuda_step(cudaGetLastError(), step_name);
    check_cuda_step(cudaDeviceSynchronize(), step_name);
}
