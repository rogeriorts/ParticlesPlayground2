#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <data/math_operations.h>
#include <string_view>
#include <type_traits>

// The quantities of a simulation and their scopes, as in quantities.h of the original
// ParticlesPlayground: the same names (they are the names of the groups and datasets of the
// output files), one table instead of parallel lists. To add a quantity: add it to Quantity
// (before the end), give it its row in quantity_table (same position), and enable it where it
// is made (see ParticlesPlaygroundSolver::initialize).

// A scope: the records of a scope all have one entry per item of the scope.
enum class QuantityScope : std::uint8_t
{
    particle_data, // one entry per particle
};
inline constexpr std::size_t number_of_quantity_scopes = 1;

inline constexpr std::array<std::string_view, number_of_quantity_scopes> quantity_scope_names{
    "PARTICLE_DATA",
};

enum class Quantity : std::uint8_t
{
    particle_positions,  // Real3, m
    particle_sizes,      // Real, m (the size of the particle group)
    particle_group_ids,  // int16, the index of the particle group (short in the original)
    particle_velocities, // Real3, m/s
    particle_is_active,  // bool, false once the particle has left the domain (it is removed)
};
inline constexpr std::size_t number_of_quantities = 5;

// The type of one entry, which is also the type written in the files
enum class QuantityDataType : std::uint8_t
{
    real,    // Real
    real3,   // Real3 (x, y, z)
    int16,   // std::int16_t
    boolean, // bool, written in the files as 8 bit integers (0 or 1)
};

struct QuantityInfo
{
    Quantity quantity;
    std::string_view name;
    QuantityScope scope;
    QuantityDataType data_type;
    bool saved_on_disk; // written in the output files
};

inline constexpr std::array<QuantityInfo, number_of_quantities> quantity_table{
    {
        {
            Quantity::particle_positions,
            "PARTICLE_POSITIONS",
            QuantityScope::particle_data,
            QuantityDataType::real3,
            true,
        },
        {
            Quantity::particle_sizes,
            "PARTICLE_SIZES",
            QuantityScope::particle_data,
            QuantityDataType::real,
            true,
        },
        {
            Quantity::particle_group_ids,
            "PARTICLE_GROUP_IDS",
            QuantityScope::particle_data,
            QuantityDataType::int16,
            true,
        },
        {
            Quantity::particle_velocities,
            "PARTICLE_VELOCITIES",
            QuantityScope::particle_data,
            QuantityDataType::real3,
            true,
        },
        {
            Quantity::particle_is_active,
            "PARTICLE_IS_ACTIVE",
            QuantityScope::particle_data,
            QuantityDataType::boolean,
            true,
        },
    },
};

// The position of a quantity in quantity_table, which is also its record number in the
// memory manager and its index in the data bag of the kernels.
constexpr std::size_t index_of(Quantity quantity)
{
    return static_cast<std::size_t>(quantity);
}
constexpr std::size_t index_of(QuantityScope scope)
{
    return static_cast<std::size_t>(scope);
}

// Every row is at the position of its quantity
constexpr bool quantity_table_is_in_order()
{
    for (std::size_t index = 0; index < quantity_table.size(); ++index)
    {
        if (index_of(quantity_table.at(index).quantity) != index)
        {
            return false;
        }
    }
    return true;
}
static_assert(quantity_table_is_in_order(), "quantity_table must follow the order of Quantity");

constexpr const QuantityInfo &info_of(Quantity quantity)
{
    return quantity_table.at(index_of(quantity));
}
constexpr std::string_view name_of(Quantity quantity)
{
    return info_of(quantity).name;
}
constexpr std::string_view name_of(QuantityScope scope)
{
    return quantity_scope_names.at(index_of(scope));
}

// The QuantityDataType of a C++ type
template <class T> constexpr QuantityDataType data_type_of()
{
    if constexpr (std::is_same_v<T, Real>)
    {
        return QuantityDataType::real;
    }
    else if constexpr (std::is_same_v<T, Real3>)
    {
        return QuantityDataType::real3;
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        return QuantityDataType::boolean;
    }
    else
    {
        static_assert(std::is_same_v<T, std::int16_t>, "not a type of a quantity");
        return QuantityDataType::int16;
    }
}

// A bool is one byte, which the files store as an 8 bit integer
static_assert(sizeof(bool) == 1, "PARTICLE_IS_ACTIVE is written as one byte per particle");

// Bytes of one entry
constexpr std::size_t size_of(QuantityDataType type)
{
    switch (type)
    {
    case QuantityDataType::real:
        return sizeof(Real);
    case QuantityDataType::real3:
        return sizeof(Real3);
    case QuantityDataType::int16:
        return sizeof(std::int16_t);
    case QuantityDataType::boolean:
        return sizeof(bool);
    }
    return 0;
}
