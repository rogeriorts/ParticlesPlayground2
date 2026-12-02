#include <configuration/particles_playground_configuration.h>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <gui/session_log.h>
#include <iterator>
#include <string>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

// PPG_TEST_DATA_DIR (tests/test_session_log/) is set by tests/CMakeLists.txt

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace
{
// 2026-12-02 14:03:11, always
std::tm fixed_time()
{
    std::tm time{};
    time.tm_year = 2026 - 1900;
    time.tm_mon = 11;
    time.tm_mday = 2;
    time.tm_hour = 14;
    time.tm_min = 3;
    time.tm_sec = 11;
    return time;
}

std::string read_text(const fs::path &path)
{
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
} // namespace

TEST_CASE("the session log starts with a header")
{
    SessionLog log(fixed_time);
    log.session_started("ParticlesPlayground2");

    CHECK_THAT(log.get_text(), ContainsSubstring(" ParticlesPlayground2 session log\n"));
    CHECK_THAT(log.get_text(), ContainsSubstring(" Started   2026-12-02 14:03:11\n"));
    CHECK_THAT(log.get_text(), ContainsSubstring(" Log file  (not saved to a file)\n"));
}

TEST_CASE("an event is one line with the time")
{
    SessionLog log(fixed_time);
    log.event(R"(Saved C:\\work\\a.json)");
    CHECK(log.get_text() == "\n[14:03:11] Saved C:\\\\work\\\\a.json\n");
}

TEST_CASE("opening a file writes its read report, step by step")
{
    SessionLog log(fixed_time);
    const fs::path file = fs::path(PPG_TEST_DATA_DIR) / "only_project_name.json";
    ConfigurationReadReport report;
    (void)ParticlesPlaygroundConfiguration::read_file(file, report);
    log.file_opened(report);

    const std::string &text = log.get_text();
    CHECK_THAT(text, ContainsSubstring("[14:03:11] Open configuration file\n"));
    CHECK_THAT(text, ContainsSubstring(file.string()));
    CHECK_THAT(text, ContainsSubstring("Step 1  Read the file"));
    CHECK_THAT(text, ContainsSubstring("project_name"));
    CHECK_THAT(text, ContainsSubstring("absent"));
    CHECK_THAT(text, ContainsSubstring("=> Opened."));
}

TEST_CASE("a file that cannot be read is logged as not opened")
{
    SessionLog log(fixed_time);
    ConfigurationReadReport report;
    CHECK_THROWS(ParticlesPlaygroundConfiguration::read_file("does_not_exist.json", report));
    log.file_opened(report);
    CHECK_THAT(log.get_text(), ContainsSubstring("FAILED"));
    CHECK_THAT(log.get_text(), ContainsSubstring("=> NOT opened."));
}

TEST_CASE("every entry also goes to the log file and to the listener")
{
    const fs::path folder = fs::temp_directory_path() / "ppg2_session_log";
    fs::remove_all(folder);
    fs::create_directories(folder);

    SessionLog log(fixed_time);
    CHECK(log.session_file_name() == "session_2026-12-02_14-03-11.log");
    const fs::path file = folder / log.session_file_name();
    REQUIRE(log.set_file(file));
    CHECK(log.get_file() == file);

    std::string heard;
    log.set_listener([&heard](const std::string &entry) { heard += entry; });
    log.session_started("ParticlesPlayground2");
    log.event("Session ended");

    CHECK(heard == log.get_text());
    CHECK_THAT(read_text(file), ContainsSubstring("Log file  " + file.string()));
    CHECK_THAT(read_text(file), ContainsSubstring("[14:03:11] Session ended"));

    SECTION("a log file that cannot be opened keeps the log in memory only")
    {
        SessionLog other(fixed_time);
        CHECK(!other.set_file(folder / "missing_folder" / "x.log"));
        CHECK(other.get_file().empty());
    }
    // The folder is not removed here: the log file is still open (Windows refuses), and the
    // next run clears it first.
}
