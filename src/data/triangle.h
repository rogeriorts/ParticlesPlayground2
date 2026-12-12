#pragma once

#include <data/math_operations.h>

// A triangle of a geometry: its three vertices, in m. Seen from the outside of the surface
// they go counterclockwise (the convention of STL files), so (b - a) x (c - a) points out.
struct Triangle
{
    Real3 a{0, 0, 0};
    Real3 b{0, 0, 0};
    Real3 c{0, 0, 0};
};
