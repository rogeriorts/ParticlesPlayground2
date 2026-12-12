#include <solver/geometry_import.h>

#include <solver/stl_file.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
Real squared_length(const Real3 &from, const Real3 &to)
{
    const Real3 between = to - from;
    return dot_product(between);
}

Real3 middle(const Real3 &p, const Real3 &q)
{
    return (p + q) * static_cast<Real>(0.5); // the same from both triangles of the edge
}

std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return text;
}

bool ends_with(const std::string &text, const std::string &end)
{
    return text.size() >= end.size() &&
           text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The bytes of a value, as they are in memory
template <class T> void append_bytes(std::string &content, const T &value)
{
    std::array<char, sizeof(T)> bytes{};
    std::memcpy(bytes.data(), &value, sizeof(T));
    content.append(bytes.data(), bytes.size());
}

std::array<float, 3> as_floats(const Real3 &point)
{
    return {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z)};
}

std::array<float, 3> unit_normal(const Triangle &triangle)
{
    const Real3 u = triangle.b - triangle.a;
    const Real3 v = triangle.c - triangle.a;
    Real3 normal;
    normal.x = (u.y * v.z) - (u.z * v.y);
    normal.y = (u.z * v.x) - (u.x * v.z);
    normal.z = (u.x * v.y) - (u.y * v.x);
    const Real length = norm(normal);
    if (length > 0)
    {
        normal = normal * (1 / length);
    }
    return as_floats(normal);
}
} // namespace

Real maximum_edge_length(const std::vector<Triangle> &triangles)
{
    Real largest = 0;
    for (const Triangle &triangle : triangles)
    {
        largest = std::max({
            largest,
            squared_length(triangle.a, triangle.b),
            squared_length(triangle.b, triangle.c),
            squared_length(triangle.c, triangle.a),
        });
    }
    return std::sqrt(largest);
}

bool exceeds_original_edge(Real maximum_edge_size, Real original_maximum_edge)
{
    return maximum_edge_size > original_maximum_edge * (1 + edge_size_tolerance);
}

std::vector<Triangle> refine_triangles(const std::vector<Triangle> &triangles,
                                       Real maximum_edge_size)
{
    if (!(maximum_edge_size > 0) || !std::isfinite(maximum_edge_size))
    {
        throw std::invalid_argument("the maximum edge size must be greater than 0 (m)");
    }
    const Real limit = maximum_edge_size * (1 + edge_size_tolerance);
    const Real squared_limit = limit * limit;

    std::vector<Triangle> refined;
    std::vector<Triangle> pending(triangles.rbegin(), triangles.rend());
    while (!pending.empty())
    {
        const Triangle triangle = pending.back();
        pending.pop_back();
        const auto &[a, b, c] = triangle;
        const Real ab = squared_length(a, b);
        const Real bc = squared_length(b, c);
        const Real ca = squared_length(c, a);
        const Real longest = std::max({ab, bc, ca});
        if (longest <= squared_limit)
        {
            refined.push_back(triangle);
        }
        else if (ab == longest)
        {
            const Real3 m = middle(a, b);
            pending.push_back({m, b, c});
            pending.push_back({a, m, c});
        }
        else if (bc == longest)
        {
            const Real3 m = middle(b, c);
            pending.push_back({a, m, c});
            pending.push_back({a, b, m});
        }
        else
        {
            const Real3 m = middle(c, a);
            pending.push_back({m, b, c});
            pending.push_back({a, b, m});
        }
        if (refined.size() + pending.size() > maximum_simulation_triangles)
        {
            throw std::runtime_error(
                "the maximum edge size is too small: it would make more than " +
                std::to_string(maximum_simulation_triangles) + " triangles");
        }
    }
    return refined;
}

ImportedGeometry import_geometry(const fs::path &file, std::optional<Real> maximum_edge_size)
{
    std::vector<Triangle> original = read_stl_file(file);
    ImportedGeometry geometry;
    geometry.original_count = original.size();
    geometry.original_maximum_edge = maximum_edge_length(original);
    if (maximum_edge_size.has_value() &&
        exceeds_original_edge(*maximum_edge_size, geometry.original_maximum_edge))
    {
        geometry.warning = "the maximum edge size (" + std::to_string(*maximum_edge_size) +
                           " m) is larger than the largest edge of the file (" +
                           std::to_string(geometry.original_maximum_edge) +
                           " m): triangles are never merged, those of the file are used";
        maximum_edge_size.reset();
    }
    geometry.triangles = maximum_edge_size.has_value()
                             ? refine_triangles(original, *maximum_edge_size)
                             : std::move(original);
    return geometry;
}

void write_stl_file(const fs::path &path, const std::vector<Triangle> &triangles)
{
    std::string content = "binary STL of ParticlesPlayground2";
    content.resize(80, ' ');
    append_bytes(content, static_cast<std::uint32_t>(triangles.size()));
    for (const Triangle &triangle : triangles)
    {
        append_bytes(content, unit_normal(triangle));
        append_bytes(content, as_floats(triangle.a));
        append_bytes(content, as_floats(triangle.b));
        append_bytes(content, as_floats(triangle.c));
        content.append(2, '\0'); // attributes
    }
    std::ofstream file(path, std::ios::binary);
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    file.close();
    if (!file)
    {
        throw std::runtime_error("could not write " + path.u8string());
    }
}

std::string geometry_file_stem(const std::string &name)
{
    std::string stem = name;
    for (char &letter : stem)
    {
        if (static_cast<unsigned char>(letter) < 32 ||
            std::string("<>:\"/\\|?*").find(letter) != std::string::npos)
        {
            letter = '_';
        }
    }
    return stem;
}

std::vector<std::string> store_project_geometries(const std::vector<GeometryDefinition> &geometries,
                                                  const fs::path &configuration_folder,
                                                  const fs::path &project_folder)
{
    const fs::path folder = project_folder / project_geometries_folder;
    std::vector<std::string> errors;
    std::set<std::string> stems; // in lower case: Windows file names do not have case
    if (!geometries.empty())
    {
        fs::create_directories(folder);
    }
    for (const GeometryDefinition &definition : geometries)
    {
        // two names can give the same file name ("a:b" and "a?b")
        std::string stem = geometry_file_stem(definition.get_name());
        for (int number = 2; !stems.insert(lowercase(stem)).second; ++number)
        {
            stem = geometry_file_stem(definition.get_name()) + " " + std::to_string(number);
        }
        try
        {
            const fs::path source = geometry_file_path(definition, configuration_folder);
            const ImportedGeometry geometry =
                import_geometry(source, definition.get_maximum_edge_size());
            const fs::path original = folder / fs::u8path(stem + original_geometry_suffix);
            std::error_code not_there;
            if (!fs::equivalent(source, original, not_there))
            {
                fs::copy_file(source, original, fs::copy_options::overwrite_existing);
            }
            write_stl_file(folder / fs::u8path(stem + simulation_geometry_suffix),
                           geometry.triangles);
        }
        catch (const std::exception &error)
        {
            errors.push_back("geometry \"" + definition.get_name() + "\": " + error.what());
        }
    }

    // The files of geometries that are not listed any more
    std::error_code no_folder;
    std::vector<fs::path> stale;
    for (const auto &entry : fs::directory_iterator(folder, no_folder))
    {
        const std::string file = entry.path().filename().u8string();
        for (const std::string suffix : {original_geometry_suffix, simulation_geometry_suffix})
        {
            if (ends_with(file, suffix) &&
                stems.count(lowercase(file.substr(0, file.size() - suffix.size()))) == 0)
            {
                stale.push_back(entry.path());
            }
        }
    }
    for (const fs::path &file : stale)
    {
        fs::remove(file);
    }
    return errors;
}
