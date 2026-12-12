#pragma once

#include <data/kernel_type.h>
#include <data/math_operations.h>

// The SPH kernel W(r, h): the weight of a neighbor at distance r for the smoothing length h,
// calculate_kernel of the original ParticlesPlayground in 3D (the simulations here are 3D).
// It is normalized: its integral over the space is 1, so the kernel sum of particles of
// volume V at rest is about 1 / V.
//
// Wendland C2 (support 2 h), q = r / h:  21 / (256 pi h^3) (2 - q)^4 (2 q + 1)
// Quintic spline (support 3 h):          1 / (120 pi h^3) [(3 - q)^5 - 6 (2 - q)^5 (q <= 2)
//                                                          + 15 (1 - q)^5 (q <= 1)]
// Both are 0 from their support on.

inline constexpr double sph_pi = 3.14159265358979323846;
inline constexpr Real wendland_3d_constant = static_cast<Real>(21.0 / (256.0 * sph_pi));
inline constexpr Real quintic_3d_constant = static_cast<Real>(1.0 / (120.0 * sph_pi));

inline __host__ __device__ Real calculate_kernel(Real distance, Real smoothing_length,
                                                 KernelType kernel_type)
{
    const Real q = distance / smoothing_length;
    const Real h3 = smoothing_length * smoothing_length * smoothing_length;
    if (kernel_type == KernelType::wendland)
    {
        if (q >= static_cast<Real>(2))
        {
            return static_cast<Real>(0);
        }
        const Real a = static_cast<Real>(2) - q;
        return (wendland_3d_constant / h3) * (a * a * a * a) *
               ((static_cast<Real>(2) * q) + static_cast<Real>(1));
    }
    if (q >= static_cast<Real>(3))
    {
        return static_cast<Real>(0);
    }
    const Real a = static_cast<Real>(3) - q;
    Real sum = a * a * a * a * a;
    if (q < static_cast<Real>(2))
    {
        const Real b = static_cast<Real>(2) - q;
        sum -= static_cast<Real>(6) * (b * b * b * b * b);
    }
    if (q < static_cast<Real>(1))
    {
        const Real c = static_cast<Real>(1) - q;
        sum += static_cast<Real>(15) * (c * c * c * c * c);
    }
    return (quintic_3d_constant / h3) * sum;
}
