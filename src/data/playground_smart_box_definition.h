#pragma once

#include <cstdint>
#include <data/math_operations.h>
#include <stdexcept>
#include <string>
#include <utility>

// How a box was given: by center + dimensions, or by lower + upper limits. Both describe the
// same box; the configuration file is written back in the form the user chose.
enum class BoxDefinitionMode : std::uint8_t
{
    center_and_dimensions,
    lower_and_upper_limits,
};

// Axis-aligned box region. Based on PlaygroundSmartBoxDefinition of the original
// ParticlesPlayground: it can be defined by center + dimensions, or by lower + upper
// bounds, and it keeps all four quantities consistent.
class PlaygroundSmartBoxDefinition
{
  public:
    // Name that identifies the box (set from the "name" key of the configuration file).
    void set_name(std::string new_name)
    {
        name = std::move(new_name);
    }

    [[nodiscard]] const std::string &get_name() const
    {
        return name;
    }

    [[nodiscard]] bool get_is_defined() const
    {
        return is_defined;
    }

    void set_center_and_dimensions(Real3 center, Real3 dimensions)
    {
        if (dimensions.x <= 0 || dimensions.y <= 0 || dimensions.z <= 0)
        {
            throw std::runtime_error("Box dimensions must be positive real numbers");
        }

        box_center = center;
        box_dimensions = dimensions;
        box_lower_bounds = center - dimensions * static_cast<Real>(0.5);
        box_upper_bounds = box_lower_bounds + dimensions;
        definition_mode = BoxDefinitionMode::center_and_dimensions;
        is_defined = true;
    }

    void set_box_bounds(Real3 lower_bounds, Real3 upper_bounds)
    {
        const Real3 dimensions = upper_bounds - lower_bounds;
        if (dimensions.x <= 0 || dimensions.y <= 0 || dimensions.z <= 0)
        {
            throw std::runtime_error("Upper bounds must be greater than lower bounds");
        }

        box_lower_bounds = lower_bounds;
        box_upper_bounds = upper_bounds;
        box_center = static_cast<Real>(0.5) * (lower_bounds + upper_bounds);
        box_dimensions = dimensions;
        definition_mode = BoxDefinitionMode::lower_and_upper_limits;
        is_defined = true;
    }

    // Which setter defined the box last (how it is written to the configuration file).
    [[nodiscard]] BoxDefinitionMode get_definition_mode() const
    {
        return definition_mode;
    }

    [[nodiscard]] Real3 get_box_center() const
    {
        return box_center;
    }
    [[nodiscard]] Real3 get_box_dimensions() const
    {
        return box_dimensions;
    }
    [[nodiscard]] Real3 get_box_lower_bounds() const
    {
        return box_lower_bounds;
    }
    [[nodiscard]] Real3 get_box_upper_bounds() const
    {
        return box_upper_bounds;
    }

  private:
    std::string name;
    Real3 box_center{0, 0, 0};
    Real3 box_dimensions{0, 0, 0};
    Real3 box_lower_bounds{0, 0, 0};
    Real3 box_upper_bounds{0, 0, 0};
    BoxDefinitionMode definition_mode{BoxDefinitionMode::lower_and_upper_limits};
    bool is_defined{false};
};
