#pragma once

#include <cstdint>
#include <data/math_operations.h>
#include <stdexcept>
#include <string>
#include <utility>

// The two types of material of the original ParticlesPlayground (Material::is_solid there).
enum class MaterialType : std::uint8_t
{
    fluid, // has a viscosity
    solid,
};

// A fluid or solid material: a name, its density at rest (the initial density) and, for a
// fluid, its viscosity. Units are SI. Based on Material and PlaygroundMaterial of the original
// ParticlesPlayground. The setters refuse values out of range (std::runtime_error) and then
// change nothing; the name rules (not empty, unique) are checked by the configuration.
class MaterialDefinition
{
  public:
    explicit MaterialDefinition(MaterialType material_type = MaterialType::fluid)
        : type(material_type)
    {
    }

    [[nodiscard]] MaterialType get_type() const
    {
        return type;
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
        if (type != MaterialType::fluid)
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

  private:
    MaterialType type{MaterialType::fluid};
    std::string name;
    Real density{1000};
    Real viscosity{0.001};
};
