#pragma once

#include <cstdint>
#include <data/quantities.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Which value of a vector quantity (Real3) colors the particles. A scalar quantity has one value,
// so its component is always magnitude (it is not used).
enum class ColorComponent : std::uint8_t
{
    magnitude, // the length of the vector
    x,
    y,
    z,
};

// How the particles are colored in the 3D view: by a quantity saved on disk (and, for a vector,
// one of its components), or with one solid color when `quantity` is empty.
struct ParticleColoring
{
    std::optional<Quantity> quantity;
    ColorComponent component{ColorComponent::magnitude};
};

[[nodiscard]] inline bool operator==(const ParticleColoring &left, const ParticleColoring &right)
{
    return left.quantity == right.quantity && left.component == right.component;
}
[[nodiscard]] inline bool operator!=(const ParticleColoring &left, const ParticleColoring &right)
{
    return !(left == right);
}

// The names of the components in the configuration file
[[nodiscard]] constexpr std::string_view color_component_name(ColorComponent component)
{
    switch (component)
    {
    case ColorComponent::magnitude:
        return "magnitude";
    case ColorComponent::x:
        return "x";
    case ColorComponent::y:
        return "y";
    case ColorComponent::z:
        return "z";
    }
    return "magnitude";
}
[[nodiscard]] inline std::optional<ColorComponent> color_component_from_name(std::string_view name)
{
    for (const ColorComponent component :
         {ColorComponent::magnitude, ColorComponent::x, ColorComponent::y, ColorComponent::z})
    {
        if (color_component_name(component) == name)
        {
            return component;
        }
    }
    return std::nullopt;
}

// A coloring as the configuration keeps it: a scalar quantity always has magnitude, and no
// quantity (solid color) too.
[[nodiscard]] inline ParticleColoring normalized(ParticleColoring coloring)
{
    if (!coloring.quantity.has_value() ||
        info_of(*coloring.quantity).data_type != QuantityDataType::real3)
    {
        coloring.component = ColorComponent::magnitude;
    }
    return coloring;
}

// The text of a coloring in the window and on the color bar: "PARTICLE_SIZES",
// "PARTICLE_POSITIONS Magnitude", "PARTICLE_POSITIONS (x)" ..., empty for solid color.
[[nodiscard]] inline std::string coloring_label(const ParticleColoring &coloring)
{
    if (!coloring.quantity.has_value())
    {
        return {};
    }
    std::string label(name_of(*coloring.quantity));
    if (info_of(*coloring.quantity).data_type != QuantityDataType::real3)
    {
        return label;
    }
    if (coloring.component == ColorComponent::magnitude)
    {
        return label + " Magnitude";
    }
    return label + " (" + std::string(color_component_name(coloring.component)) + ")";
}

// Every coloring the user can choose, in the order of the list in the window: solid color, then
// each quantity saved on disk in the order of quantity_table, a vector as its magnitude and its
// x, y and z.
[[nodiscard]] inline std::vector<ParticleColoring> coloring_options()
{
    std::vector<ParticleColoring> options{ParticleColoring{}};
    for (const QuantityInfo &info : quantity_table)
    {
        if (!can_color_particles(info))
        {
            continue;
        }
        if (info.data_type == QuantityDataType::real3)
        {
            for (const ColorComponent component : {
                     ColorComponent::magnitude,
                     ColorComponent::x,
                     ColorComponent::y,
                     ColorComponent::z,
                 })
            {
                options.push_back(ParticleColoring{info.quantity, component});
            }
        }
        else
        {
            options.push_back(ParticleColoring{info.quantity, ColorComponent::magnitude});
        }
    }
    return options;
}
