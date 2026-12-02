#pragma once

#include <cstdint>
#include <data/math_operations.h>
#include <string>
#include <utility>

// Where the seed point of a volumetric source is.
enum class SeedPointMode : std::uint8_t
{
    center, // the center of its box region (follows the box when it moves)
    custom, // a point given by the user, inside its box region
};

// A volumetric source: a box region of the configuration, a seed point in it, and the particle
// group of the particles it creates. It refers to its box region and its particle group by name,
// like the domain does, so it never dangles when they change. The rules that involve them (they
// exist, a custom seed point is inside the box) are checked by ParticlesPlaygroundConfiguration.
class VolumetricSource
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

    // The name of the box region of this source
    void set_box_region(std::string box_name)
    {
        box_region = std::move(box_name);
    }
    [[nodiscard]] const std::string &get_box_region() const
    {
        return box_region;
    }

    // The name of the particle group of the particles of this source
    void set_particle_group(std::string group_name)
    {
        particle_group = std::move(group_name);
    }
    [[nodiscard]] const std::string &get_particle_group() const
    {
        return particle_group;
    }

    // The seed point is the center of the box region
    void set_seed_point_at_center()
    {
        seed_point_mode = SeedPointMode::center;
    }
    // The seed point is this point
    void set_custom_seed_point(Real3 point)
    {
        custom_seed_point = point;
        seed_point_mode = SeedPointMode::custom;
    }
    [[nodiscard]] SeedPointMode get_seed_point_mode() const
    {
        return seed_point_mode;
    }
    // The point given by the user; meaningful only when the mode is custom.
    [[nodiscard]] Real3 get_custom_seed_point() const
    {
        return custom_seed_point;
    }

  private:
    std::string name;
    std::string box_region;
    std::string particle_group;
    SeedPointMode seed_point_mode{SeedPointMode::center};
    Real3 custom_seed_point{0, 0, 0};
};
