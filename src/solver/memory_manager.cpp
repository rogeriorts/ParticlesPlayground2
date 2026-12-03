#include <solver/memory_manager.h>

#include <cuda_runtime_api.h>

#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace
{
void check_cuda(cudaError_t error, const char *what)
{
    if (error != cudaSuccess)
    {
        throw std::runtime_error(std::string("memory manager: ") + what + ": " +
                                 cudaGetErrorString(error));
    }
}

GpuMemory allocate_on_gpu(std::size_t bytes)
{
    if (bytes == 0)
    {
        return {nullptr}; // an empty array has no memory, on both sides
    }
    void *pointer = nullptr;
    check_cuda(cudaMalloc(&pointer, bytes), "cannot allocate GPU memory");
    return GpuMemory(pointer);
}
} // namespace

void GpuMemoryDeleter::operator()(void *pointer) const noexcept
{
    (void)cudaFree(pointer); // nothing can be done about an error while freeing
}

MemoryManager::MemoryManager(std::size_t number_of_scopes, std::size_t number_of_records)
    : records(number_of_records), scope_sizes(number_of_scopes, 0),
      cpu_addresses(number_of_records, nullptr), gpu_addresses(number_of_records, nullptr)
{
}

void MemoryManager::set_scope_size(std::size_t scope, std::size_t count)
{
    scope_sizes.at(scope) = count;
}

void MemoryManager::resize_scope(std::size_t scope, std::size_t count)
{
    scope_sizes.at(scope) = count;
    for (std::size_t id = 0; id < records.size(); ++id)
    {
        Record &record = records[id];
        if (!record.registered || record.scope != scope)
        {
            continue;
        }
        record.count = count;
        if (record.on_cpu)
        {
            allocate_cpu(id);
        }
        if (record.on_gpu)
        {
            allocate_gpu(id);
            const std::size_t bytes = count * record.element_size;
            if (bytes > 0)
            {
                check_cuda(cudaMemset(record.gpu_data.get(), 0, bytes),
                           "cannot fill GPU memory with zeros");
            }
        }
    }
}

std::size_t MemoryManager::get_scope_size(std::size_t scope) const
{
    return scope_sizes.at(scope);
}

const MemoryManager::Record &MemoryManager::record_at(std::size_t id) const
{
    if (id >= records.size())
    {
        throw std::logic_error("memory manager: there is no record " + std::to_string(id));
    }
    return records[id];
}

MemoryManager::Record &MemoryManager::record_at(std::size_t id)
{
    if (id >= records.size())
    {
        throw std::logic_error("memory manager: there is no record " + std::to_string(id));
    }
    return records[id];
}

void MemoryManager::register_raw(std::size_t id, std::size_t scope, std::size_t element_size,
                                 std::type_index type, RunMode run_mode, const void *source)
{
    Record &record = record_at(id);
    if (record.registered)
    {
        throw std::logic_error("memory manager: record " + std::to_string(id) +
                               " is already registered");
    }
    Record new_record;
    new_record.registered = true;
    new_record.scope = scope;
    new_record.element_size = element_size;
    new_record.count = scope_sizes.at(scope);
    new_record.type = type;
    record = std::move(new_record);

    const std::size_t bytes = record.count * record.element_size;
    try
    {
        if (run_mode == RunMode::cpu)
        {
            allocate_cpu(id);
            if (source != nullptr && bytes > 0)
            {
                std::memcpy(record.cpu_data.data(), source, bytes);
            }
        }
        else
        {
            allocate_gpu(id);
            if (bytes > 0)
            {
                if (source != nullptr)
                {
                    check_cuda(
                        cudaMemcpy(record.gpu_data.get(), source, bytes, cudaMemcpyHostToDevice),
                        "cannot copy to the GPU");
                }
                else
                {
                    check_cuda(cudaMemset(record.gpu_data.get(), 0, bytes),
                               "cannot fill GPU memory with zeros");
                }
            }
        }
    }
    catch (...)
    {
        free_record(id); // all or nothing
        throw;
    }
}

void MemoryManager::allocate_cpu(std::size_t id)
{
    Record &record = record_at(id);
    record.cpu_data.assign(record.count * record.element_size, std::byte{0});
    record.on_cpu = true;
    cpu_addresses[id] = record.cpu_data.empty() ? nullptr : record.cpu_data.data();
}

void MemoryManager::allocate_gpu(std::size_t id)
{
    Record &record = record_at(id);
    record.gpu_data = allocate_on_gpu(record.count * record.element_size);
    record.on_gpu = true;
    gpu_addresses[id] = record.gpu_data.get();
    gpu_addresses_changed = true;
}

void MemoryManager::free_record(std::size_t id)
{
    Record &record = record_at(id);
    if (record.on_gpu)
    {
        gpu_addresses_changed = true;
    }
    record = Record{};
    cpu_addresses[id] = nullptr;
    gpu_addresses[id] = nullptr;
}

void MemoryManager::reset()
{
    for (std::size_t id = 0; id < records.size(); ++id)
    {
        free_record(id);
    }
}

bool MemoryManager::is_registered(std::size_t id) const
{
    return record_at(id).registered;
}

bool MemoryManager::is_allocated(std::size_t id, RunMode run_mode) const
{
    const Record &record = record_at(id);
    return run_mode == RunMode::cpu ? record.on_cpu : record.on_gpu;
}

std::size_t MemoryManager::get_record_scope(std::size_t id) const
{
    return record_at(id).scope;
}

std::size_t MemoryManager::get_record_count(std::size_t id) const
{
    return record_at(id).count;
}

std::size_t MemoryManager::get_element_size(std::size_t id) const
{
    return record_at(id).element_size;
}

void MemoryManager::check_type(std::size_t id, std::type_index type) const
{
    const Record &record = record_at(id);
    if (!record.registered)
    {
        throw std::logic_error("memory manager: record " + std::to_string(id) +
                               " is not registered");
    }
    if (record.type != type)
    {
        throw std::logic_error("memory manager: record " + std::to_string(id) + " holds " +
                               record.type.name() + ", not " + type.name());
    }
}

void *MemoryManager::address_of(std::size_t id, RunMode run_mode) const
{
    if (!is_allocated(id, run_mode))
    {
        throw std::runtime_error(
            "memory manager: record " + std::to_string(id) +
            (run_mode == RunMode::cpu ? " is not on the CPU" : " is not on the GPU"));
    }
    return run_mode == RunMode::cpu ? cpu_addresses[id] : gpu_addresses[id];
}

const void *MemoryManager::get_bytes(std::size_t id, RunMode run_mode) const
{
    return address_of(id, run_mode);
}

void *MemoryManager::get_bytes(std::size_t id, RunMode run_mode)
{
    return address_of(id, run_mode);
}

void MemoryManager::copy_to_gpu(std::size_t id)
{
    Record &record = record_at(id);
    if (!record.on_cpu)
    {
        throw std::runtime_error("memory manager: record " + std::to_string(id) +
                                 " has no CPU copy to send to the GPU");
    }
    if (!record.on_gpu)
    {
        allocate_gpu(id);
    }
    const std::size_t bytes = record.count * record.element_size;
    if (bytes > 0)
    {
        check_cuda(cudaMemcpy(record.gpu_data.get(), record.cpu_data.data(), bytes,
                              cudaMemcpyHostToDevice),
                   "cannot copy to the GPU");
    }
}

void MemoryManager::copy_to_cpu(std::size_t id)
{
    Record &record = record_at(id);
    if (!record.on_gpu)
    {
        throw std::runtime_error("memory manager: record " + std::to_string(id) +
                                 " has no GPU copy to bring to the CPU");
    }
    if (!record.on_cpu)
    {
        allocate_cpu(id);
    }
    const std::size_t bytes = record.count * record.element_size;
    if (bytes > 0)
    {
        check_cuda(cudaMemcpy(record.cpu_data.data(), record.gpu_data.get(), bytes,
                              cudaMemcpyDeviceToHost),
                   "cannot copy from the GPU");
    }
}

void **MemoryManager::get_data_addresses(RunMode run_mode)
{
    if (run_mode == RunMode::cpu)
    {
        return cpu_addresses.data();
    }
    if (gpu_addresses_changed || gpu_addresses_on_device == nullptr)
    {
        const std::size_t bytes = gpu_addresses.size() * sizeof(void *);
        if (gpu_addresses_on_device == nullptr)
        {
            gpu_addresses_on_device = allocate_on_gpu(bytes);
        }
        check_cuda(cudaMemcpy(gpu_addresses_on_device.get(),
                              static_cast<const void *>(gpu_addresses.data()), bytes,
                              cudaMemcpyHostToDevice),
                   "cannot copy the data addresses to the GPU");
        gpu_addresses_changed = false;
    }
    return static_cast<void **>(gpu_addresses_on_device.get());
}
