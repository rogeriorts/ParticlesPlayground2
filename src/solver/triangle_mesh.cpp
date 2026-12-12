#include <solver/triangle_mesh.h>

#include <solver/vertex_search.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace
{
// The first vertex of the group of `vertex_id` (union find, with path halving)
std::size_t first_of(std::vector<std::size_t> &same_as, std::size_t vertex_id)
{
    while (same_as[vertex_id] != vertex_id)
    {
        same_as[vertex_id] = same_as[same_as[vertex_id]];
        vertex_id = same_as[vertex_id];
    }
    return vertex_id;
}
} // namespace

Real minimum_edge_length(const std::vector<Triangle> &triangles)
{
    Real smallest = std::numeric_limits<Real>::infinity();
    for (const Triangle &triangle : triangles)
    {
        for (const Real3 &edge :
             {triangle.b - triangle.a, triangle.c - triangle.b, triangle.a - triangle.c})
        {
            const Real squared = dot_product(edge);
            if (squared > 0)
            {
                smallest = std::min(smallest, squared);
            }
        }
    }
    return std::isfinite(smallest) ? std::sqrt(smallest) : 0;
}

TriangleMesh weld_vertices(const std::vector<Triangle> &triangles)
{
    TriangleMesh mesh;
    const Real tolerance = weld_tolerance_fraction * minimum_edge_length(triangles);
    if (!(tolerance > 0))
    {
        return mesh; // no triangle has an edge
    }

    // The three vertices of every triangle, one triangle after the other, as an STL file has
    // them: a vertex shared by several triangles is there once for each of them
    std::vector<Real3> duplicated_vertices;
    duplicated_vertices.reserve(3 * triangles.size());
    for (const Triangle &triangle : triangles)
    {
        duplicated_vertices.push_back(triangle.a);
        duplicated_vertices.push_back(triangle.b);
        duplicated_vertices.push_back(triangle.c);
    }

    // The pairs of them that are at the same place make groups, one for each vertex of the mesh
    std::vector<std::size_t> same_as(duplicated_vertices.size());
    std::iota(same_as.begin(), same_as.end(), std::size_t{0});
    for (const NeighborsPair &pair : search_points_within(duplicated_vertices, tolerance))
    {
        const std::size_t home_id = first_of(same_as, static_cast<std::size_t>(pair.home_id));
        const std::size_t near_id = first_of(same_as, static_cast<std::size_t>(pair.near_id));
        same_as[std::max(home_id, near_id)] = std::min(home_id, near_id);
    }

    // The vertex of the mesh of each duplicated vertex: the groups numbered in the order they
    // appear. The first of a group has its smallest id, so it is numbered before the others.
    std::vector<std::int32_t> vertex_id_of(duplicated_vertices.size());
    for (std::size_t duplicated_id = 0; duplicated_id < duplicated_vertices.size(); ++duplicated_id)
    {
        const std::size_t first_id = first_of(same_as, duplicated_id);
        if (first_id == duplicated_id)
        {
            vertex_id_of[duplicated_id] = static_cast<std::int32_t>(mesh.vertices.size());
            mesh.vertices.push_back(duplicated_vertices[duplicated_id]);
        }
        else
        {
            vertex_id_of[duplicated_id] = vertex_id_of[first_id];
        }
    }

    mesh.triangles.reserve(triangles.size());
    for (std::size_t triangle_id = 0; triangle_id < triangles.size(); ++triangle_id)
    {
        const int3 ids{
            vertex_id_of[3 * triangle_id],
            vertex_id_of[(3 * triangle_id) + 1],
            vertex_id_of[(3 * triangle_id) + 2],
        };
        if (ids.x != ids.y && ids.y != ids.z && ids.z != ids.x)
        {
            mesh.triangles.push_back(ids);
        }
    }
    return mesh;
}

TriangleMesh make_geometry_mesh(const std::vector<std::vector<Triangle>> &geometries)
{
    constexpr auto largest_id = static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max());
    TriangleMesh mesh;
    for (const std::vector<Triangle> &triangles : geometries)
    {
        const TriangleMesh geometry = weld_vertices(triangles);
        if (mesh.vertices.size() + geometry.vertices.size() > largest_id ||
            mesh.triangles.size() + geometry.triangles.size() > largest_id)
        {
            throw std::runtime_error("the geometries have more than 2147483647 triangles or "
                                     "vertices");
        }
        const auto offset = static_cast<std::int32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(), geometry.vertices.begin(),
                             geometry.vertices.end());
        for (const int3 &ids : geometry.triangles)
        {
            mesh.triangles.push_back({ids.x + offset, ids.y + offset, ids.z + offset});
        }
    }
    return mesh;
}
