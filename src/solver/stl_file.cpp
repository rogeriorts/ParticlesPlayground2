#include <solver/stl_file.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{
constexpr std::size_t binary_header_size = 80;
constexpr std::size_t binary_start = binary_header_size + sizeof(std::uint32_t);
// A binary triangle: normal and three vertices (12 floats), then 2 bytes of attributes
constexpr std::size_t binary_triangle_size = (12 * sizeof(float)) + 2;

// The triangle count of a binary file, if the size of `content` is the one it gives
bool binary_triangle_count(const std::string &content, std::size_t &count)
{
    if (content.size() < binary_start)
    {
        return false;
    }
    std::uint32_t written = 0;
    std::memcpy(&written, content.data() + binary_header_size, sizeof(written));
    count = written;
    return content.size() == binary_start + (count * binary_triangle_size);
}

// Vertex `vertex` (0 to 2) of the binary triangle starting at `triangle`
Real3 binary_vertex(const char *triangle, std::size_t vertex)
{
    std::array<float, 3> values{};
    // after the normal (3 floats)
    std::memcpy(values.data(), triangle + ((3 + (3 * vertex)) * sizeof(float)), sizeof(values));
    Real3 point;
    point.x = static_cast<Real>(values[0]);
    point.y = static_cast<Real>(values[1]);
    point.z = static_cast<Real>(values[2]);
    return point;
}

std::vector<Triangle> read_binary(const std::string &content, std::size_t count)
{
    std::vector<Triangle> triangles(count);
    for (std::size_t triangle_id = 0; triangle_id < count; ++triangle_id)
    {
        const char *start = content.data() + binary_start + (triangle_id * binary_triangle_size);
        triangles[triangle_id] = {
            binary_vertex(start, 0),
            binary_vertex(start, 1),
            binary_vertex(start, 2),
        };
    }
    return triangles;
}

// The vertices of an ASCII file: every "vertex x y z", three per "facet"
std::vector<Triangle> read_ascii(const std::string &content)
{
    std::istringstream words(content);
    std::vector<Triangle> triangles;
    std::vector<Real3> vertices; // of the facet being read
    std::string word;
    bool ended = false;
    while (words >> word)
    {
        if (word == "vertex")
        {
            Real3 point;
            if (!(words >> point.x >> point.y >> point.z))
            {
                throw std::runtime_error("a vertex does not have three numbers");
            }
            vertices.push_back(point);
        }
        else if (word == "endfacet")
        {
            if (vertices.size() != 3)
            {
                throw std::runtime_error("a facet does not have three vertices");
            }
            triangles.push_back({vertices[0], vertices[1], vertices[2]});
            vertices.clear();
        }
        else if (word == "endsolid")
        {
            ended = true;
        }
    }
    if (!ended || !vertices.empty())
    {
        throw std::runtime_error("the file is cut short (no \"endsolid\")");
    }
    return triangles;
}

bool is_finite(const Real3 &point)
{
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}
} // namespace

std::vector<Triangle> read_stl_file(const std::filesystem::path &path)
{
    const auto fail = [&path](const std::string &reason)
    { return std::runtime_error("STL file " + path.u8string() + ": " + reason); };

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        throw fail("could not open it");
    }
    const std::string content{std::istreambuf_iterator<char>(file),
                              std::istreambuf_iterator<char>()};

    std::vector<Triangle> triangles;
    std::size_t count = 0;
    if (binary_triangle_count(content, count))
    {
        triangles = read_binary(content, count);
    }
    else if (content.rfind("solid", 0) == 0)
    {
        try
        {
            triangles = read_ascii(content);
        }
        catch (const std::runtime_error &error)
        {
            throw fail(error.what());
        }
    }
    else
    {
        throw fail("it is not an STL file (binary of the size of its triangle count, or ASCII "
                   "starting with \"solid\")");
    }

    if (triangles.empty())
    {
        throw fail("it has no triangles");
    }
    for (const Triangle &triangle : triangles)
    {
        if (!is_finite(triangle.a) || !is_finite(triangle.b) || !is_finite(triangle.c))
        {
            throw fail("a coordinate is not a finite number");
        }
    }
    return triangles;
}
