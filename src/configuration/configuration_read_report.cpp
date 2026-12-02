#include <configuration/configuration_read_report.h>

#include <algorithm>
#include <cstddef>
#include <sstream>

namespace
{
constexpr std::size_t min_key_width = 24;
constexpr std::size_t max_key_width = 40;
constexpr std::size_t status_width = 9;
constexpr std::size_t step_title_width = 46;
constexpr int spaces_per_depth = 2;

// A line under a step starts under the step's title
std::string under_step(const std::string &text)
{
    std::string line(8, ' ');
    line += text;
    return line;
}

const char *status_label(KeyStatus status)
{
    switch (status)
    {
    case KeyStatus::found:
        return "found";
    case KeyStatus::not_in_file:
        return "absent";
    case KeyStatus::added:
        return "ADDED";
    case KeyStatus::error:
        return "ERROR";
    }
    return "?";
}

std::string padded(std::string text, std::size_t width, char fill = ' ')
{
    if (text.size() < width)
    {
        text.append(width - text.size(), fill);
    }
    return text;
}

// "Step 1  Read the file ........................ ok"
std::string step_line(int number, const std::string &title, const std::string &outcome)
{
    std::string line = "Step " + std::to_string(number) + "  " + title;
    if (outcome.empty())
    {
        return line;
    }
    return padded(line + " ", step_title_width, '.') + " " + outcome;
}

std::string key_text(const ReportLine &line)
{
    return std::string(static_cast<std::size_t>(line.depth * spaces_per_depth), ' ') + line.key;
}

std::size_t count(const ConfigurationReadReport &report, KeyStatus status)
{
    return static_cast<std::size_t>(std::count_if(report.keys.begin(), report.keys.end(),
                                                  [status](const ReportLine &line)
                                                  { return line.status == status; }));
}
} // namespace

std::string format_read_report(const ConfigurationReadReport &report, const std::string &indent)
{
    std::ostringstream out;
    const auto write = [&out, &indent](const std::string &line) { out << indent << line << '\n'; };

    // Step 1: open the file and read the json
    write(step_line(1, "Read the file", report.file_read ? "ok" : "FAILED"));
    if (!report.file_read)
    {
        write(under_step(report.error));
        write(step_line(3, "Result", ""));
        write(under_step("The file was not opened. The configuration shown before is kept."));
        return out.str();
    }

    // Step 2: every key of every item, aligned in columns
    std::size_t key_width = min_key_width;
    for (const ReportLine &line : report.keys)
    {
        key_width = std::max(key_width, key_text(line).size() + 2);
    }
    key_width = std::min(key_width, max_key_width);

    write(step_line(2, "Check the keys", report.error.empty() ? "ok" : "FAILED"));
    for (const ReportLine &line : report.keys)
    {
        std::string text = under_step(padded(key_text(line), key_width));
        text += padded(status_label(line.status), status_width);
        text += line.detail;
        while (!text.empty() && text.back() == ' ')
        {
            text.pop_back();
        }
        write(text);
    }

    // Step 3: what it all means
    write(step_line(3, "Result", ""));
    if (!report.error.empty())
    {
        write(under_step("Not opened: " + report.error));
        write(under_step("The configuration shown before is kept."));
        return out.str();
    }
    write(under_step("The configuration was loaded (" + std::to_string(report.keys.size()) +
                     " keys checked)."));
    const std::size_t absent = count(report, KeyStatus::not_in_file);
    if (absent > 0)
    {
        std::string line = std::to_string(absent);
        line += absent == 1 ? " optional key is" : " optional keys are";
        line += " not in the file (marked absent): their default is used.";
        write(under_step(line));
    }
    if (report.added_defaults.empty())
    {
        write(under_step("No visualization settings were missing."));
    }
    else
    {
        const std::size_t added = report.added_defaults.size();
        std::string line = std::to_string(added);
        line += added == 1 ? " missing visualization setting was"
                           : " missing visualization settings were";
        line += " added with the default value:";
        write(under_step(line));
        for (const std::string &setting : report.added_defaults)
        {
            write(under_step("  - " + setting));
        }
        write(under_step("They are not in the file yet: save to write them."));
    }
    return out.str();
}
