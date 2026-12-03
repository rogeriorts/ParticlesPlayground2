#pragma once

#include <solver/memory_manager.h>
#include <data/quantities.h>
#include <stdexcept>
#include <string>
#include <vector>

// Gives the records of the memory manager their meaning, as the QuantitiesManager of the
// original ParticlesPlayground: each record is a Quantity (record number = index_of(quantity)),
// with the name, scope and type of its row in quantity_table. A quantity is *enabled* when it
// has data. The solver fills it, the output files are written from it (PlaygroundIOManager),
// and the post processor reads it (also after reading it back from a file). Kernels get its
// data bag, get_data_bag(run_mode), indexed by index_of(quantity).
class QuantitiesManager
{
  public:
    QuantitiesManager() : memory(number_of_quantity_scopes, number_of_quantities)
    {
    }

    // The number of entries of the quantities of a scope (e.g. the number of particles). Set it
    // before enabling them.
    void set_scope_size(QuantityScope scope, std::size_t count)
    {
        memory.set_scope_size(index_of(scope), count);
    }
    [[nodiscard]] std::size_t get_scope_size(QuantityScope scope) const
    {
        return memory.get_scope_size(index_of(scope));
    }
    // A new size for a scope whose quantities are already enabled: they get that many entries,
    // filled with zeros (their data is not kept; see MemoryManager::resize_scope).
    void resize_scope(QuantityScope scope, std::size_t count)
    {
        memory.resize_scope(index_of(scope), count);
    }

    // Enables a quantity filled with zeros. T must be its type (std::logic_error otherwise, or
    // if it is already enabled).
    template <class T> void enable_quantity(Quantity quantity, RunMode run_mode)
    {
        check_type<T>(quantity);
        memory.register_record<T>(index_of(quantity), index_of(info_of(quantity).scope), run_mode);
    }

    // Enables a quantity with a copy of `source` (a helper array of the initialization), which
    // must have the size of its scope.
    template <class T>
    void enable_quantity_and_copy_from_source(Quantity quantity, const std::vector<T> &source,
                                              RunMode run_mode)
    {
        check_type<T>(quantity);
        const std::size_t expected = get_scope_size(info_of(quantity).scope);
        if (source.size() != expected)
        {
            throw std::logic_error("quantities manager: " + std::string(name_of(quantity)) +
                                   " gets " + std::to_string(source.size()) +
                                   " entries, its scope has " + std::to_string(expected));
        }
        memory.register_and_copy_record<T>(index_of(quantity), index_of(info_of(quantity).scope),
                                           source.data(), run_mode);
    }

    void disable_quantity(Quantity quantity)
    {
        memory.free_record(index_of(quantity));
    }
    // Disables every quantity and sets every scope size to 0
    void reset()
    {
        memory.reset();
        for (std::size_t scope = 0; scope < number_of_quantity_scopes; ++scope)
        {
            memory.set_scope_size(scope, 0);
        }
    }

    [[nodiscard]] bool is_enabled(Quantity quantity) const
    {
        return memory.is_registered(index_of(quantity));
    }
    [[nodiscard]] bool is_on(Quantity quantity, RunMode run_mode) const
    {
        return memory.is_allocated(index_of(quantity), run_mode);
    }

    // The array of a quantity on that side (see MemoryManager::get_data)
    template <class T> [[nodiscard]] T *get_quantity(Quantity quantity, RunMode run_mode)
    {
        return memory.get_data<T>(index_of(quantity), run_mode);
    }
    template <class T>
    [[nodiscard]] const T *get_quantity(Quantity quantity, RunMode run_mode) const
    {
        return memory.get_data<T>(index_of(quantity), run_mode);
    }
    // Without its type, for reading and writing files (the type is info_of(quantity))
    [[nodiscard]] void *get_quantity_bytes(Quantity quantity, RunMode run_mode)
    {
        return memory.get_bytes(index_of(quantity), run_mode);
    }
    [[nodiscard]] const void *get_quantity_bytes(Quantity quantity, RunMode run_mode) const
    {
        return memory.get_bytes(index_of(quantity), run_mode);
    }

    void copy_quantity_to_gpu(Quantity quantity)
    {
        memory.copy_to_gpu(index_of(quantity));
    }
    void copy_quantity_to_cpu(Quantity quantity)
    {
        memory.copy_to_cpu(index_of(quantity));
    }

    // For kernels: the address of every quantity on that side, indexed by index_of(quantity)
    [[nodiscard]] void **get_data_bag(RunMode run_mode)
    {
        return memory.get_data_addresses(run_mode);
    }

    [[nodiscard]] MemoryManager &get_memory_manager()
    {
        return memory;
    }

  private:
    template <class T> static void check_type(Quantity quantity)
    {
        if (data_type_of<T>() != info_of(quantity).data_type)
        {
            throw std::logic_error("quantities manager: " + std::string(name_of(quantity)) +
                                   " is not of this type");
        }
    }

    MemoryManager memory;
};
