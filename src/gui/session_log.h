#pragma once

#include <configuration/configuration_read_report.h>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

// The session log of the window: what happened since the window was opened, as readable text.
// Opening a configuration file writes the full read report (step by step, every key of every
// item, missing keys, added defaults, errors); other events are one line with the time.
//
// Every entry goes to the text kept here, to an optional log file (one per session), and to an
// optional listener (the Session Log panel of the window). No Qt in here, so it is tested
// without a window.
//
// Example:
//
//   ══════════════════════════════════════════════════════════════════════════
//    ParticlesPlayground2 session log
//    Started   2026-12-02 14:03:11
//    Log file  C:\Users\...\logs\session_2026-12-02_14-03-11.log
//   ══════════════════════════════════════════════════════════════════════════
//
//   [14:03:12] Open configuration file
//              C:\repos\ParticlesPlayground2\tmp\03_dam_break_3d.json
//   ──────────────────────────────────────────────────────────────────────────
//     Step 1  Read the file ................................ ok
//     ...
//
//   [14:05:00] Saved C:\repos\ParticlesPlayground2\tmp\03_dam_break_3d.json
class SessionLog
{
  public:
    // Gives the local time now. Tests pass a fixed time.
    using Clock = std::function<std::tm()>;

    explicit SessionLog(Clock clock = local_time_now);

    // Also writes every entry to this file from now on (appending). Returns false, and writes
    // only to memory, if the file cannot be opened.
    bool set_file(const std::filesystem::path &path);
    [[nodiscard]] const std::filesystem::path &get_file() const
    {
        return file_path;
    }
    // Name for this session's log file, from the clock: "session_2026-12-02_14-03-11.log".
    [[nodiscard]] std::string session_file_name() const;

    // Called with the text of each new entry (ends with a new line).
    void set_listener(std::function<void(const std::string &)> listener);

    // --- entries ---------------------------------------------------------------
    void session_started(const std::string &application);
    // The read report of a configuration file, opened or not (see ConfigurationReadReport).
    void file_opened(const ConfigurationReadReport &report);
    // One line: "[14:05:00] message"
    void event(const std::string &message);

    [[nodiscard]] const std::string &get_text() const
    {
        return text;
    }

    [[nodiscard]] static std::tm local_time_now();

  private:
    void append(const std::string &entry);
    [[nodiscard]] std::string time_of_day() const; // "14:05:00"

    Clock clock;
    std::string text;
    std::filesystem::path file_path;
    std::ofstream file;
    std::function<void(const std::string &)> listener;
};
