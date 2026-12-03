#pragma once

#include <cstddef>
#include <cstdint>
#include <data/run_mode.h>
#include <memory>
#include <typeindex>
#include <typeinfo>
#include <vector>

// Frees CUDA device memory (cudaFree)
struct GpuMemoryDeleter
{
    void operator()(void *pointer) const noexcept;
};
using GpuMemory = std::unique_ptr<void, GpuMemoryDeleter>;

// Generic owner of the data of a simulation, based on the MemoryManager of the original
// ParticlesPlayground. It knows nothing of what the data means: QuantitiesManager gives the
// records their names.
//
// A *record* is an array, identified by a number (0 to number_of_records - 1). Each record
// belongs to a *scope*, and every record of a scope has the size of its scope (for example
// every per-particle record has one entry per particle). A record can have a copy on the CPU,
// on the GPU, or both, and is moved between them with copy_to_gpu / copy_to_cpu.
//
// For kernels, get_data_addresses(run_mode) is the "data bag" of the original: an array with
// the address of every record on that side (null when the record is not there), indexed by
// record number. On the GPU it is itself in device memory, so a kernel gets one pointer and
// finds every record in it, as in launch_same_phase_pressure_filter.
//
// Differences from the original, on purpose:
//   - every record always owns its memory (no record points at a caller's array, which could
//     be freed while the record still uses it),
//   - get_data<T> checks that T is the type the record was registered with,
//   - memory is freed by RAII (std::vector on the CPU, GpuMemory on the GPU),
//   - CUDA errors throw std::runtime_error with CUDA's message.
// Not yet ported: resizing a scope keeping its data, and the memory pool of temporary arrays.
class MemoryManager
{
  public:
    MemoryManager(std::size_t number_of_scopes, std::size_t number_of_records);

    [[nodiscard]] std::size_t get_number_of_records() const
    {
        return records.size();
    }

    // The number of entries of every record of `scope`. Takes effect for the records registered
    // after it.
    void set_scope_size(std::size_t scope, std::size_t count);
    // Sets the size of `scope` and gives every record of it already registered that many
    // entries, on each side it is on, filled with zeros: its data is NOT kept (as the
    // original's reallocate_whole_scope_data). For arrays that are rebuilt after it, such as
    // the grid and the list of neighbors.
    void resize_scope(std::size_t scope, std::size_t count);
    [[nodiscard]] std::size_t get_scope_size(std::size_t scope) const;

    // Registers record `id` of `scope`, of the size of its scope, filled with zeros, on the
    // side of `run_mode`. Throws std::logic_error if it is already registered or a number is
    // out of range.
    template <class T> void register_record(std::size_t id, std::size_t scope, RunMode run_mode)
    {
        register_raw(id, scope, sizeof(T), typeid(T), run_mode, nullptr);
    }

    // Same, with a copy of `source` (size of the scope entries) instead of zeros.
    template <class T>
    void register_and_copy_record(std::size_t id, std::size_t scope, const T *source,
                                  RunMode run_mode)
    {
        register_raw(id, scope, sizeof(T), typeid(T), run_mode, source);
    }

    // Frees both copies of the record and unregisters it.
    void free_record(std::size_t id);
    // Frees every record (the scope sizes are kept).
    void reset();

    [[nodiscard]] bool is_registered(std::size_t id) const;
    [[nodiscard]] bool is_allocated(std::size_t id, RunMode run_mode) const;
    [[nodiscard]] std::size_t get_record_scope(std::size_t id) const;
    // Number of entries, and bytes of one entry
    [[nodiscard]] std::size_t get_record_count(std::size_t id) const;
    [[nodiscard]] std::size_t get_element_size(std::size_t id) const;

    // The array of the record on that side. Throws std::logic_error if T is not its type, and
    // std::runtime_error if it has no copy on that side.
    template <class T> [[nodiscard]] T *get_data(std::size_t id, RunMode run_mode)
    {
        check_type(id, typeid(T));
        return static_cast<T *>(get_bytes(id, run_mode));
    }
    template <class T> [[nodiscard]] const T *get_data(std::size_t id, RunMode run_mode) const
    {
        check_type(id, typeid(T));
        return static_cast<const T *>(get_bytes(id, run_mode));
    }
    // The same array without its type, for code that handles any record (reading and writing
    // files). The caller knows the layout from get_element_size.
    [[nodiscard]] void *get_bytes(std::size_t id, RunMode run_mode);
    [[nodiscard]] const void *get_bytes(std::size_t id, RunMode run_mode) const;

    // Copies the CPU array to the GPU, creating the GPU copy if needed.
    void copy_to_gpu(std::size_t id);
    // Copies the GPU array to the CPU, creating the CPU copy if needed.
    void copy_to_cpu(std::size_t id);

    // The data bag: on the CPU a host array, on the GPU a device array (updated here when a GPU
    // copy was created or freed since the last call).
    [[nodiscard]] void **get_data_addresses(RunMode run_mode);

  private:
    struct Record
    {
        bool registered{false};
        std::size_t scope{0};
        std::size_t element_size{0};
        std::size_t count{0};
        std::type_index type{typeid(void)};
        bool on_cpu{false};
        std::vector<std::byte> cpu_data;
        bool on_gpu{false};
        GpuMemory gpu_data;
    };

    void register_raw(std::size_t id, std::size_t scope, std::size_t element_size,
                      std::type_index type, RunMode run_mode, const void *source);
    [[nodiscard]] const Record &record_at(std::size_t id) const;
    [[nodiscard]] Record &record_at(std::size_t id);
    void check_type(std::size_t id, std::type_index type) const;
    // The address in cpu_addresses / gpu_addresses; throws if the record is not on that side
    [[nodiscard]] void *address_of(std::size_t id, RunMode run_mode) const;
    void allocate_cpu(std::size_t id);
    void allocate_gpu(std::size_t id);

    std::vector<Record> records;
    std::vector<std::size_t> scope_sizes;
    std::vector<void *> cpu_addresses;
    std::vector<void *> gpu_addresses;
    GpuMemory gpu_addresses_on_device;
    bool gpu_addresses_changed{true};
};
