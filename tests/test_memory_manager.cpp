#include <cstdint>
#include <cuda_runtime_api.h>
#include <solver/memory_manager.h>
#include <stdexcept>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

namespace
{
constexpr std::size_t scope_a = 0;
constexpr std::size_t scope_b = 1;

bool has_gpu()
{
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}
} // namespace

TEST_CASE("a record has the size of its scope, filled with zeros or with a copy of a source")
{
    MemoryManager memory(2, 3);
    memory.set_scope_size(scope_a, 4);
    memory.set_scope_size(scope_b, 2);

    memory.register_record<double>(0, scope_a, RunMode::cpu);
    CHECK(memory.is_registered(0));
    CHECK(memory.get_record_count(0) == 4);
    CHECK(memory.get_element_size(0) == sizeof(double));
    const double *zeros = memory.get_data<double>(0, RunMode::cpu);
    for (std::size_t index = 0; index < 4; ++index)
    {
        CHECK(zeros[index] == 0.0);
    }

    std::vector<std::int16_t> source{7, -3};
    memory.register_and_copy_record<std::int16_t>(1, scope_b, source.data(), RunMode::cpu);
    source.at(0) = 99; // the record has its own copy
    CHECK(memory.get_data<std::int16_t>(1, RunMode::cpu)[0] == 7);
    CHECK(memory.get_data<std::int16_t>(1, RunMode::cpu)[1] == -3);
    CHECK(memory.get_record_scope(1) == scope_b);
}

TEST_CASE("the memory manager refuses wrong uses")
{
    MemoryManager memory(1, 2);
    memory.set_scope_size(scope_a, 3);
    memory.register_record<double>(0, scope_a, RunMode::cpu);

    CHECK_THROWS_AS(memory.register_record<double>(0, scope_a, RunMode::cpu), std::logic_error);
    CHECK_THROWS_AS((void)memory.get_data<float>(0, RunMode::cpu), std::logic_error);  // type
    CHECK_THROWS_AS((void)memory.get_data<double>(1, RunMode::cpu), std::logic_error); // none
    CHECK_THROWS_AS(memory.register_record<double>(5, scope_a, RunMode::cpu), std::logic_error);
    CHECK_THROWS_AS((void)memory.get_data<double>(0, RunMode::gpu), std::runtime_error);
}

TEST_CASE("the CPU data bag has the address of every record, by record number")
{
    MemoryManager memory(1, 3);
    memory.set_scope_size(scope_a, 5);
    memory.register_record<double>(0, scope_a, RunMode::cpu);
    memory.register_record<int>(2, scope_a, RunMode::cpu);

    void **bag = memory.get_data_addresses(RunMode::cpu);
    CHECK(bag[0] == memory.get_data<double>(0, RunMode::cpu));
    CHECK(bag[1] == nullptr); // not registered
    CHECK(bag[2] == memory.get_data<int>(2, RunMode::cpu));

    memory.free_record(0);
    CHECK(!memory.is_registered(0));
    CHECK(memory.get_data_addresses(RunMode::cpu)[0] == nullptr);
    memory.reset();
    CHECK(!memory.is_registered(2));
    CHECK(memory.get_scope_size(scope_a) == 5); // the scope sizes are kept
}

TEST_CASE("resizing a scope gives its records the new size, filled with zeros, on each side")
{
    MemoryManager memory(2, 3);
    memory.set_scope_size(scope_a, 2);
    memory.set_scope_size(scope_b, 3);
    const std::vector<int> source{5, 6};
    memory.register_and_copy_record<int>(0, scope_a, source.data(), RunMode::cpu);
    memory.register_record<double>(1, scope_b, RunMode::cpu);
    const bool gpu = has_gpu();
    if (gpu)
    {
        memory.copy_to_gpu(0);
    }

    memory.resize_scope(scope_a, 6);
    CHECK(memory.get_scope_size(scope_a) == 6);
    CHECK(memory.get_record_count(0) == 6);
    CHECK(memory.get_data_addresses(RunMode::cpu)[0] == memory.get_data<int>(0, RunMode::cpu));
    for (std::size_t index = 0; index < 6; ++index)
    {
        CHECK(memory.get_data<int>(0, RunMode::cpu)[index] == 0); // the data is not kept
    }
    CHECK(memory.get_record_count(1) == 3); // other scopes do not change
    if (gpu)
    {
        REQUIRE(memory.is_allocated(0, RunMode::gpu));
        std::vector<int> back(6, -1);
        REQUIRE(cudaMemcpy(back.data(), memory.get_data<int>(0, RunMode::gpu), 6 * sizeof(int),
                           cudaMemcpyDeviceToHost) == cudaSuccess);
        CHECK(back == std::vector<int>(6, 0));
    }

    // Records registered after it get the new size too
    memory.register_record<int>(2, scope_a, RunMode::cpu);
    CHECK(memory.get_record_count(2) == 6);
}

TEST_CASE("records go to the GPU and back, and kernels find them in the GPU data bag")
{
    if (!has_gpu())
    {
        SKIP("no CUDA device");
    }
    MemoryManager memory(1, 2);
    memory.set_scope_size(scope_a, 3);
    const std::vector<double> source{1.5, 2.5, -4.0};
    memory.register_and_copy_record<double>(0, scope_a, source.data(), RunMode::cpu);

    memory.copy_to_gpu(0);
    CHECK(memory.is_allocated(0, RunMode::gpu));

    // The GPU data bag is a device array holding the device address of record 0
    void **device_bag = memory.get_data_addresses(RunMode::gpu);
    REQUIRE(device_bag != nullptr);
    std::vector<void *> bag_on_host(2, nullptr);
    REQUIRE(cudaMemcpy(static_cast<void *>(bag_on_host.data()),
                       static_cast<const void *>(device_bag), 2 * sizeof(void *),
                       cudaMemcpyDeviceToHost) == cudaSuccess);
    CHECK(bag_on_host[0] == memory.get_data<double>(0, RunMode::gpu));
    CHECK(bag_on_host[1] == nullptr);

    // Change the GPU copy, then bring it back
    const std::vector<double> changed{9.0, 8.0, 7.0};
    REQUIRE(cudaMemcpy(memory.get_data<double>(0, RunMode::gpu), changed.data(), 3 * sizeof(double),
                       cudaMemcpyHostToDevice) == cudaSuccess);
    memory.copy_to_cpu(0);
    CHECK(memory.get_data<double>(0, RunMode::cpu)[2] == 7.0);

    // A record made on the GPU only, filled with zeros, then copied to the CPU
    memory.register_record<int>(1, scope_a, RunMode::gpu);
    CHECK(!memory.is_allocated(1, RunMode::cpu));
    memory.copy_to_cpu(1);
    CHECK(memory.get_data<int>(1, RunMode::cpu)[1] == 0);
}
