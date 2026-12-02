#pragma once

#include <cstdint>
#include <data/math_operations.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

// The two kinds of material of the original ParticlesPlayground (Material::is_solid there).
enum class MaterialKind : std::uint8_t
{
    fluid, // has a viscosity
    solid, // has a Young's modulus
};

// Thermal properties of a material, in SI units. Given all together, or not at all (no heat
// transfer for that material). In the original ParticlesPlayground: set_thermal_properties, with
// -1 standing for "not given"; here "not given" is an empty std::optional.
struct ThermalProperties
{
    Real conductivity{0};                  // W/(m K), > 0
    Real specific_heat{0};                 // J/(kg K), > 0
    Real thermal_expansion_coefficient{0}; // 1/K, >= 0 (0: the density does not change)
    Real reference_temperature{0};         // K, > 0 (the temperature of the density)
};

// Throws std::runtime_error, naming the property, if a thermal property is out of its range.
inline void check_thermal_properties(const ThermalProperties &thermal)
{
    if (!(thermal.conductivity > 0))
    {
        throw std::runtime_error("\"conductivity\" must be greater than 0 (W/(m K))");
    }
    if (!(thermal.specific_heat > 0))
    {
        throw std::runtime_error("\"specific_heat\" must be greater than 0 (J/(kg K))");
    }
    if (!(thermal.thermal_expansion_coefficient >= 0))
    {
        throw std::runtime_error("\"thermal_expansion_coefficient\" must be 0 or more (1/K)");
    }
    if (!(thermal.reference_temperature > 0))
    {
        throw std::runtime_error(
            "\"reference_temperature\" must be greater than 0 (kelvin, e.g. 293.15)");
    }
}

// A fluid or solid material: a name, its density at rest (the initial density), the property of
// its kind (viscosity of a fluid, Young's modulus of a solid) and, optionally, its thermal
// properties. Units are SI. Based on Material and PlaygroundMaterial of the original
// ParticlesPlayground. The setters refuse values out of range (std::runtime_error) and then
// change nothing; the name rules (not empty, unique) are checked by the configuration.
class MaterialDefinition
{
  public:
    explicit MaterialDefinition(MaterialKind material_kind = MaterialKind::fluid)
        : kind(material_kind)
    {
    }

    [[nodiscard]] MaterialKind get_kind() const
    {
        return kind;
    }

    void set_name(std::string new_name)
    {
        name = std::move(new_name);
    }
    [[nodiscard]] const std::string &get_name() const
    {
        return name;
    }

    // kg/m3, > 0
    void set_density(Real value)
    {
        if (!(value > 0))
        {
            throw std::runtime_error("\"density\" must be greater than 0 (kg/m3)");
        }
        density = value;
    }
    [[nodiscard]] Real get_density() const
    {
        return density;
    }

    // Dynamic viscosity of a fluid, Pa s, > 0. Throws std::logic_error for a solid.
    void set_viscosity(Real value)
    {
        if (kind != MaterialKind::fluid)
        {
            throw std::logic_error("a solid material has no viscosity");
        }
        if (!(value > 0))
        {
            throw std::runtime_error("\"viscosity\" must be greater than 0 (Pa s)");
        }
        viscosity = value;
    }
    [[nodiscard]] Real get_viscosity() const
    {
        return viscosity;
    }

    // Young's modulus of a solid, Pa, > 0. Throws std::logic_error for a fluid.
    void set_youngs_modulus(Real value)
    {
        if (kind != MaterialKind::solid)
        {
            throw std::logic_error("a fluid material has no Young's modulus");
        }
        if (!(value > 0))
        {
            throw std::runtime_error("\"youngs_modulus\" must be greater than 0 (Pa)");
        }
        youngs_modulus = value;
    }
    [[nodiscard]] Real get_youngs_modulus() const
    {
        return youngs_modulus;
    }

    // All the thermal properties, or none (std::nullopt: no heat transfer).
    void set_thermal_properties(std::optional<ThermalProperties> properties)
    {
        if (properties.has_value())
        {
            check_thermal_properties(*properties);
        }
        thermal = properties;
    }
    [[nodiscard]] const std::optional<ThermalProperties> &get_thermal_properties() const
    {
        return thermal;
    }

  private:
    MaterialKind kind{MaterialKind::fluid};
    std::string name;
    Real density{1000};
    Real viscosity{0.001};
    Real youngs_modulus{1.0e9};
    std::optional<ThermalProperties> thermal;
};
