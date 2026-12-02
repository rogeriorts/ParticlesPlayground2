#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The SPH kernel: the smoothing function that weights the neighbors of a particle. The same two
// as the original ParticlesPlayground (WendlandKernel, QuinticKernel).
enum class KernelType : std::uint8_t
{
    wendland,
    quintic,
};

// Every kernel type, in the order shown in the window
inline constexpr std::array<KernelType, 2> all_kernel_types{
    KernelType::wendland,
    KernelType::quintic,
};

// The name of a kernel type in the configuration file: "wendland" or "quintic"
inline std::string_view kernel_type_name(KernelType type)
{
    return type == KernelType::quintic ? "quintic" : "wendland";
}

// The kernel type with this name in the configuration file, if there is one
inline std::optional<KernelType> kernel_type_from_name(const std::string &name)
{
    for (const KernelType type : all_kernel_types)
    {
        if (kernel_type_name(type) == name)
        {
            return type;
        }
    }
    return std::nullopt;
}
