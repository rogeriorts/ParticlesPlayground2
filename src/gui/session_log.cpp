#include <gui/session_log.h>

#include <iomanip>
#include <sstream>
#include <utility>

namespace
{
constexpr int rule_width = 78;

// A line of `count` copies of a (UTF-8) box drawing character
std::string rule(const char *character)
{
    std::string line;
    for (int i = 0; i < rule_width; ++i)
    {
        line += character;
    }
    return line;
}

std::string formatted(const std::tm &time, const char *format)
{
    std::ostringstream out;
    out << std::put_time(&time, format);
    return out.str();
}

// Lines under "[14:05:00] " start here
constexpr const char *continuation = "           "; // 11 spaces
} // namespace

SessionLog::SessionLog(Clock clock) : clock(std::move(clock))
{
}

std::tm SessionLog::local_time_now()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    return local;
}

bool SessionLog::set_file(const std::filesystem::path &path)
{
    std::ofstream opened(path, std::ios::app);
    if (!opened.is_open())
    {
        return false;
    }
    file = std::move(opened);
    file_path = path;
    return true;
}

std::string SessionLog::session_file_name() const
{
    return "session_" + formatted(clock(), "%Y-%m-%d_%H-%M-%S") + ".log";
}

void SessionLog::set_listener(std::function<void(const std::string &)> new_listener)
{
    listener = std::move(new_listener);
}

std::string SessionLog::time_of_day() const
{
    return formatted(clock(), "%H:%M:%S");
}

void SessionLog::append(const std::string &entry)
{
    text += entry;
    if (file.is_open())
    {
        file << entry;
        file.flush(); // the log is complete even if the program stops
    }
    if (listener)
    {
        listener(entry);
    }
}

void SessionLog::session_started(const std::string &application)
{
    std::string entry = rule("\xE2\x95\x90") + "\n"; // ═
    entry += " " + application + " session log\n";
    entry += " Started   " + formatted(clock(), "%Y-%m-%d %H:%M:%S") + "\n";
    entry += " Log file  " +
             (file_path.empty() ? std::string("(not saved to a file)") : file_path.string()) + "\n";
    entry += rule("\xE2\x95\x90") + "\n";
    append(entry);
}

void SessionLog::file_opened(const ConfigurationReadReport &report)
{
    std::string entry = "\n[" + time_of_day() + "] Open configuration file\n";
    entry += continuation + report.file + "\n";
    entry += rule("\xE2\x94\x80") + "\n"; // ─
    entry += format_read_report(report, "  ");
    entry += succeeded(report) ? "  => Opened.\n" : "  => NOT opened.\n";
    append(entry);
}

void SessionLog::event(const std::string &message)
{
    append("\n[" + time_of_day() + "] " + message + "\n");
}
