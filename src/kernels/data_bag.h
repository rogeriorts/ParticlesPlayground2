#pragma once

#include <cstddef>
#include <cstdint>
#include <data/math_operations.h>
#include <data/neighbors_pair.h>
#include <data/quantities.h>

// How the steps read the quantities, in one place: a slim version of DataBagHandler of the
// original ParticlesPlayground. It wraps the data bag of QuantitiesManager::get_data_bag(run_mode)
// (the address of every quantity on one side, indexed by index_of(quantity)) and is passed to the
// steps by value, on the CPU and on the GPU.
//
// Unlike the original handler it only reads data: the physics (the kernel, and later the rules
// between fluid and solid particles) stays in the steps. Its access is typed from quantity_table,
// so bag.get<Quantity::particle_positions>() is a Real3 * and a wrong type does not compile, and
// it reads only the value it needs (the per-group arrays, not whole group structs). Constants of
// a step (the timestep, the kernel type...) are arguments of the step, not entries of the bag.

// A value of both particles of a pair of neighbors. (Not `near`: <windows.h> defines it as a
// macro.)
template <class T> struct Pair
{
    T home;
    T neighbor;
};

class DataBag
{
  public:
    __host__ __device__ explicit DataBag(void **data_bag) : data_bag(data_bag)
    {
    }

    // The array of a quantity
    template <Quantity quantity>
    [[nodiscard]] __host__ __device__ QuantityType<quantity> *get() const
    {
        return static_cast<QuantityType<quantity> *>(data_bag[index_of(quantity)]);
    }

    // The values of a quantity for both particles of a pair
    template <Quantity quantity>
    [[nodiscard]] __host__ __device__ Pair<QuantityType<quantity>>
    get_pair(const NeighborsPair &pair) const
    {
        const QuantityType<quantity> *values = get<quantity>();
        return {values[pair.home_id], values[pair.near_id]};
    }

    // --- one particle ---------------------------------------------------------------

    // False once the particle has left the domain (PARTICLE_IS_ACTIVE)
    [[nodiscard]] __host__ __device__ bool is_active(std::size_t particle_id) const
    {
        return get<Quantity::particle_is_active>()[particle_id];
    }

    // The index of its particle group (PARTICLE_GROUP_IDS)
    [[nodiscard]] __host__ __device__ std::int16_t group_of(std::size_t particle_id) const
    {
        return get<Quantity::particle_group_ids>()[particle_id];
    }

    // The smoothing length of its group (PARTICLE_GROUP_SMOOTHING_LENGTHS)
    [[nodiscard]] __host__ __device__ Real smoothing_length_of(std::size_t particle_id) const
    {
        return get<Quantity::particle_group_smoothing_lengths>()[group_of(particle_id)];
    }

    // The mass of its group (PARTICLE_GROUP_MASSES)
    [[nodiscard]] __host__ __device__ Real mass_of(std::size_t particle_id) const
    {
        return get<Quantity::particle_group_masses>()[group_of(particle_id)];
    }

    // --- a pair of neighbors --------------------------------------------------------

    // The smoothing length of the pair: the mean of the two, as in the original
    [[nodiscard]] __host__ __device__ Real mean_smoothing_length(const NeighborsPair &pair) const
    {
        return (smoothing_length_of(static_cast<std::size_t>(pair.home_id)) +
                smoothing_length_of(static_cast<std::size_t>(pair.near_id))) *
               static_cast<Real>(0.5);
    }

    // The distance between the two particles
    [[nodiscard]] __host__ __device__ Real distance(const NeighborsPair &pair) const
    {
        const Pair<Real3> positions = get_pair<Quantity::particle_positions>(pair);
        return norm(positions.home - positions.neighbor);
    }

  private:
    void **data_bag;
};

// Adds to a value that other threads may change at the same time and returns its old value:
// an atomic add on the GPU, a plain add on the CPU (whose loop runs one item at a time)
template <class T> __host__ __device__ T atomic_add(T *value, T increment)
{
#ifdef __CUDA_ARCH__
    return atomicAdd(value, increment);
#else
    const T old = *value;
    *value += increment;
    return old;
#endif
}
