#pragma once

#include <data/math_operations.h>
#include <stdexcept>
#include <string>
#include <utility>

// A group of SPH particles: their size, their kernel factor and their material. Based on
// ParticleGroup and add_sph_particle_group(initial_spacing, smoothing_factor, material) of the
// original ParticlesPlayground: the size is the initial spacing of the particles, and the
// smoothing length of the kernel is kernel factor x size.
//
// It refers to its material by name (like a source refers to its box region), so it never
// dangles when the materials change; that the material exists is checked by the configuration.
// The setters refuse values out of range (std::runtime_error) and then change nothing.
class ParticleGroupDefinition
{
  public:
    void set_name(std::string new_name)
    {
        name = std::move(new_name);
    }
    [[nodiscard]] const std::string &get_name() const
    {
        return name;
    }

    // The particle size (initial spacing), in m, > 0
    void set_size(Real value)
    {
        if (!(value > 0))
        {
            throw std::runtime_error("\"size\" must be greater than 0 (m)");
        }
        size = value;
    }
    [[nodiscard]] Real get_size() const
    {
        return size;
    }

    // smoothing length / size, > 0 (typically 1.2 to 2)
    void set_kernel_factor(Real value)
    {
        if (!(value > 0))
        {
            throw std::runtime_error("\"kernel_factor\" must be greater than 0");
        }
        kernel_factor = value;
    }
    [[nodiscard]] Real get_kernel_factor() const
    {
        return kernel_factor;
    }

    // The smoothing length of the kernel, in m: kernel factor x size
    [[nodiscard]] Real get_smoothing_length() const
    {
        return kernel_factor * size;
    }

    // The name of the material of the particles (a fluid or a solid material)
    void set_material(std::string material_name)
    {
        material = std::move(material_name);
    }
    [[nodiscard]] const std::string &get_material() const
    {
        return material;
    }

  private:
    std::string name;
    Real size{0.01};
    Real kernel_factor{1.3};
    std::string material;
};
