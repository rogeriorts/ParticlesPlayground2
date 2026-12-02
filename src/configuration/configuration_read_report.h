#pragma once

#include <cstdint>
#include <string>
#include <vector>

// What happened, step by step, while a configuration file was read: which keys were found
// (and what they hold), which optional keys are not in the file, which visualization settings
// were added with their default values, and the error that stopped the reading, if any.
// ParticlesPlaygroundConfiguration::read_file fills it; format_read_report() turns it into the
// text of the session log.

enum class KeyStatus : std::uint8_t
{
    found,       // the key is in the file and was read
    not_in_file, // an optional key that is not in the file (detail says what that means)
    added,       // a visualization setting missing from the file, added with its default value
    error,       // the key is wrong: reading stopped here (detail is the reason)
};

struct ReportLine
{
    int depth{0};    // 0 for a top-level key, 1 for a key inside it, ...
    std::string key; // e.g. "domain", "visualization_settings", "[1] water column"
    KeyStatus status{KeyStatus::found};
    std::string detail; // e.g. "\"dam_break_3d\"", "3 box regions", "10 (default)"
};

struct ConfigurationReadReport
{
    std::string file;             // the path, as given
    bool file_read{false};        // step 1: the file was opened and is valid json
    std::vector<ReportLine> keys; // step 2: one line per key, in the order of the project tree
    std::vector<std::string> added_defaults; // e.g. "domain > visualization_settings > ..."
    std::string error; // why reading stopped; empty when the file was read completely
};

// True when the file was read completely, without error.
[[nodiscard]] inline bool succeeded(const ConfigurationReadReport &report)
{
    return report.file_read && report.error.empty();
}

// The report as aligned text for the session log, for example:
//
//   Step 1  Read the file ................................ ok
//   Step 2  Check the keys
//           project_name                  found     "dam_break_3d"
//           box_regions                   found     3 box regions
//             [0] tank                    found     lower_limit (-0.02, -0.02, -0.02) ...
//   Step 3  Result
//           Loaded: 3 box regions, domain "tank".
//
// Every line starts with `indent` spaces.
[[nodiscard]] std::string format_read_report(const ConfigurationReadReport &report,
                                             const std::string &indent = "  ");
