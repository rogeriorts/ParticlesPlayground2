#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <data/math_operations.h>
#include <data/neighbors_pair.h>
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
    particle_data,           // one entry per particle
    grid_data,               // one entry per cell of the grid of the neighbor search
    particle_neighbors_data, // one entry per pair of neighbors (room for at least all of them)
    particle_group_data,     // one entry per particle group, in the order of particle_groups
    triangle_data,           // one entry per triangle of the geometries
    vertex_data,             // one entry per vertex of the triangles
};
inline constexpr std::size_t number_of_quantity_scopes = 6;

inline constexpr std::array<std::string_view, number_of_quantity_scopes> quantity_scope_names{
    "PARTICLE_DATA",       "GRID_DATA",     "PARTICLE_NEIGHBORS_DATA",
    "PARTICLE_GROUP_DATA", "TRIANGLE_DATA", "VERTEX_DATA",
};

enum class Quantity : std::uint8_t
{
    particle_positions,  // Real3, m
    particle_sizes,      // Real, m (the size of the particle group)
    particle_group_ids,  // int16, the index of the particle group (short in the original)
    particle_velocities, // Real3, m/s
    particle_is_active,  // bool, false once the particle has left the domain (it is removed)
    // The neighbor search (search_particle_neighbors)
    number_of_neighbors,              // int32, all the neighbors of the particle (0 if removed)
    particle_neighbors_count,         // int32, the pairs the particle is home of
    index_of_first_particle_neighbor, // int32, where its pairs start in PARTICLE_NEIGHBORS
    particle_cell_index,              // int32, its cell in the grid (-1 if removed)
    grid_to_particle_mapper,          // int32, the active particles sorted by cell
    grid_cell_particle_counts,        // int32, per cell: its number of particles
    grid_cell_first_particle,         // int32, per cell: where they start in the mapper
    particle_neighbors,               // NeighborsPair, the list of neighbors (each pair once)
    particle_group_smoothing_lengths, // Real, m, per group: kernel factor x size
    // The density (calculate_particle_densities)
    sph_kernel_sum, // Real, 1/m3, the sum of the kernel over the particle and its neighbors
    particle_calculated_densities, // Real, kg/m3, kernel sum x mass (0 if removed)
    particle_group_masses,         // Real, kg, per group: material density x size^3
    // The triangles of the geometries (make_geometry_mesh), in the order of the geometries
    triangles,          // int3, per triangle: the ids of its three vertices
    vertex_coordinates, // Real3, m, per vertex
};
inline constexpr std::size_t number_of_quantities = 19;

// The type of one entry, which is also the type written in the files
enum class QuantityDataType : std::uint8_t
{
    real,           // Real
    real3,          // Real3 (x, y, z)
    int16,          // std::int16_t
    boolean,        // bool, written in the files as 8 bit integers (0 or 1)
    int32,          // std::int32_t
    neighbors_pair, // NeighborsPair (home_id, near_id)
    int3,           // int3 (x, y, z), e.g. the vertex ids of a triangle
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
        {
            Quantity::number_of_neighbors,
            "NUMBER_OF_NEIGHBORS",
            QuantityScope::particle_data,
            QuantityDataType::int32,
            true,
        },
        {
            Quantity::particle_neighbors_count,
            "PARTICLE_NEIGHBORS_COUNT",
            QuantityScope::particle_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::index_of_first_particle_neighbor,
            "INDEX_OF_FIRST_PARTICLE_NEIGHBOR",
            QuantityScope::particle_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::particle_cell_index,
            "PARTICLE_CELL_INDEX",
            QuantityScope::particle_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::grid_to_particle_mapper,
            "GRID_TO_PARTICLE_MAPPER",
            QuantityScope::particle_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::grid_cell_particle_counts,
            "GRID_CELL_PARTICLE_COUNTS",
            QuantityScope::grid_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::grid_cell_first_particle,
            "GRID_CELL_FIRST_PARTICLE",
            QuantityScope::grid_data,
            QuantityDataType::int32,
            false,
        },
        {
            Quantity::particle_neighbors,
            "PARTICLE_NEIGHBORS",
            QuantityScope::particle_neighbors_data,
            QuantityDataType::neighbors_pair,
            false,
        },
        {
            Quantity::particle_group_smoothing_lengths,
            "PARTICLE_GROUP_SMOOTHING_LENGTHS",
            QuantityScope::particle_group_data,
            QuantityDataType::real,
            false,
        },
        {
            Quantity::sph_kernel_sum,
            "SPH_KERNEL_SUM",
            QuantityScope::particle_data,
            QuantityDataType::real,
            false,
        },
        {
            Quantity::particle_calculated_densities,
            "PARTICLE_CALCULATED_DENSITIES",
            QuantityScope::particle_data,
            QuantityDataType::real,
            true,
        },
        {
            Quantity::particle_group_masses,
            "PARTICLE_GROUP_MASSES",
            QuantityScope::particle_group_data,
            QuantityDataType::real,
            false,
        },
        {
            Quantity::triangles,
            "TRIANGLES",
            QuantityScope::triangle_data,
            QuantityDataType::int3,
            true,
        },
        {
            Quantity::vertex_coordinates,
            "VERTEX_COORDINATES",
            QuantityScope::vertex_data,
            QuantityDataType::real3,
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
    else if constexpr (std::is_same_v<T, std::int32_t>)
    {
        return QuantityDataType::int32;
    }
    else if constexpr (std::is_same_v<T, NeighborsPair>)
    {
        return QuantityDataType::neighbors_pair;
    }
    else if constexpr (std::is_same_v<T, int3>)
    {
        return QuantityDataType::int3;
    }
    else
    {
        static_assert(std::is_same_v<T, std::int16_t>, "not a type of a quantity");
        return QuantityDataType::int16;
    }
}

// The C++ type of a QuantityDataType (the reverse of data_type_of)
template <QuantityDataType type> struct CppTypeOf;
template <> struct CppTypeOf<QuantityDataType::real>
{
    using type = Real;
};
template <> struct CppTypeOf<QuantityDataType::real3>
{
    using type = Real3;
};
template <> struct CppTypeOf<QuantityDataType::int16>
{
    using type = std::int16_t;
};
template <> struct CppTypeOf<QuantityDataType::boolean>
{
    using type = bool;
};
template <> struct CppTypeOf<QuantityDataType::int32>
{
    using type = std::int32_t;
};
template <> struct CppTypeOf<QuantityDataType::neighbors_pair>
{
    using type = NeighborsPair;
};
template <> struct CppTypeOf<QuantityDataType::int3>
{
    using type = int3;
};

// The C++ type of the entries of a quantity, from its row in quantity_table: e.g.
// QuantityType<Quantity::particle_positions> is Real3. Used where the quantity is known at
// compile time (DataBag::get), so a wrong type does not compile.
template <Quantity quantity>
using QuantityType = typename CppTypeOf<info_of(quantity).data_type>::type;

// Whether the particles can be colored by a quantity: one of the particles, written in the files
constexpr bool can_color_particles(const QuantityInfo &info)
{
    return info.saved_on_disk && info.scope == QuantityScope::particle_data;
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
    case QuantityDataType::int32:
        return sizeof(std::int32_t);
    case QuantityDataType::neighbors_pair:
        return sizeof(NeighborsPair);
    case QuantityDataType::int3:
        return sizeof(int3);
    }
    return 0;
}
