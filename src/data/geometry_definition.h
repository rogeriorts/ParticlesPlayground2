#pragma once

#include <cmath>
#include <data/math_operations.h>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

// A geometry made of triangles, read from an STL file (add_wall(path) of the original
// ParticlesPlayground, without its wall properties yet). It has a name, unique among the
// geometries, and the path of its file as written in the configuration file (UTF-8): absolute,
// or relative to the folder of the configuration file.
class GeometryDefinition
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

    void set_file(std::string new_file)
    {
        file = std::move(new_file);
    }
    [[nodiscard]] const std::string &get_file() const
    {
        return file;
    }

    // The longest edge the triangles of the simulation can have, in m, > 0. Without one, the
    // largest edge of the file: the triangles are those of the file.
    void set_maximum_edge_size(std::optional<Real> value)
    {
        if (value.has_value() && (!(*value > 0) || !std::isfinite(*value)))
        {
            throw std::runtime_error("\"maximum_edge_size\" must be greater than 0 (m)");
        }
        maximum_edge_size = value;
    }
    [[nodiscard]] std::optional<Real> get_maximum_edge_size() const
    {
        return maximum_edge_size;
    }

  private:
    std::string name;
    std::string file;
    std::optional<Real> maximum_edge_size;
};

// The path of the STL file of a geometry: the one written, or, when it is relative, taken from
// `folder` (the folder of the configuration file; empty for one that has no file yet).
[[nodiscard]] inline std::filesystem::path geometry_file_path(const GeometryDefinition &geometry,
                                                              const std::filesystem::path &folder)
{
    const std::filesystem::path file = std::filesystem::u8path(geometry.get_file());
    return file.is_absolute() || folder.empty() ? file : (folder / file).lexically_normal();
}

// How `file` (a path on this computer) is written in a configuration file of `folder`:
// relative to the folder, with "/", when it is inside it; otherwise as it is, absolute.
[[nodiscard]] inline std::string geometry_file_text(const std::filesystem::path &file,
                                                    const std::filesystem::path &folder)
{
    if (!folder.empty())
    {
        const std::filesystem::path relative = file.lexically_relative(folder);
        if (!relative.empty() && *relative.begin() != "..")
        {
            return relative.generic_u8string();
        }
    }
    return file.generic_u8string();
}
