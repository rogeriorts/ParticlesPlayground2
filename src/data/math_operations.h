#pragma once

// Real / Real3 definitions, same as the original ParticlesPlayground:
// Real3 is CUDA's built-in double3 (or float3 in single precision), so the same
// type is usable on host and device.
// Single precision is selected with the CMake option PPG_SINGLE_PRECISION.

#include <cmath>
#include <cuda_runtime.h>
#include <vector_types.h>

#ifdef USE_SOLVER_SINGLE_PRECISION

using Real = float;
using Real3 = float3;

#else

using Real = double;
using Real3 = double3;

#endif

inline __host__ __device__ Real3 operator-(Real3 a, const Real3 &b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    return a;
}

inline __host__ __device__ Real3 operator+(Real3 a, const Real3 &b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}

inline __host__ __device__ Real3 operator*(Real3 a, const Real &b)
{
    a.x *= b;
    a.y *= b;
    a.z *= b;
    return a;
}

inline __host__ __device__ Real3 operator*(const Real &b, Real3 a)
{
    return a * b;
}

inline __host__ __device__ Real3 operator/(Real3 a, const Real &b)
{
    a.x /= b;
    a.y /= b;
    a.z /= b;
    return a;
}

// The dot product of two vectors, as in the original
inline __host__ __device__ Real dot_product(const Real3 &a, const Real3 &b)
{
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

// The dot product of a vector with itself: its squared length
inline __host__ __device__ Real dot_product(const Real3 &a)
{
    return dot_product(a, a);
}

// The length of a vector, as in the original
inline __host__ __device__ Real norm(const Real3 &a)
{
    return sqrt(dot_product(a));
}
