#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

// Where data lives, and where the simulation runs: on the GPU (CUDA device) or on the CPU (host).
// It is both the run mode of the solver settings ("solver" > "run_mode" in the configuration
// file) and the side of a record in the memory manager.
enum class RunMode : std::uint8_t
{
    cpu,
    gpu,
};

// Every run mode, in the order of the list in the window
inline constexpr std::array<RunMode, 2> all_run_modes{RunMode::gpu, RunMode::cpu};

// The names in the configuration file
[[nodiscard]] constexpr std::string_view run_mode_name(RunMode mode)
{
    return mode == RunMode::gpu ? "gpu" : "cpu";
}
[[nodiscard]] constexpr std::optional<RunMode> run_mode_from_name(std::string_view name)
{
    for (const RunMode mode : all_run_modes)
    {
        if (run_mode_name(mode) == name)
        {
            return mode;
        }
    }
    return std::nullopt;
}
