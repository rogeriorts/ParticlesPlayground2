// ppg_postprocessor: shows the content of a configuration file in a 3D window.
//
//   ppg_postprocessor <configuration_file.json>
//   ppg_postprocessor <configuration_file.json> --screenshot <image.png>
//
// With --screenshot no window is opened: the scene is rendered off screen and saved.

#include <cstdio>
#include <exception>
#include <iostream>
#include <postprocessor/particles_playground_post_processor.h>
#include <string>
#include <vector>

namespace
{
constexpr int exit_ok = 0;
constexpr int exit_error = 1;
constexpr int exit_usage = 2;

int run(const std::vector<std::string> &arguments)
{
    const bool screenshot_mode = arguments.size() == 3 && arguments.at(1) == "--screenshot";
    if (arguments.size() != 1 && !screenshot_mode)
    {
        std::cerr << "Usage: ppg_postprocessor <configuration_file.json> "
                     "[--screenshot <image.png>]\n";
        return exit_usage;
    }

    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.read_configuration_file(arguments.at(0));

    if (post_processor.get_solver().get_box_regions().empty())
    {
        std::cerr << "Warning: the configuration file has no box_regions, nothing to draw.\n";
    }

    if (screenshot_mode)
    {
        post_processor.save_screenshot(arguments.at(2));
    }
    else
    {
        post_processor.show();
    }
    return exit_ok;
}
} // namespace

int main(int argc, char **argv)
{
    try
    {
        const std::vector<std::string> arguments(argv + 1, argv + argc);
        return run(arguments);
    }
    catch (const std::exception &error)
    {
        // fputs, not std::cerr: it cannot throw, so no exception can leave main
        std::fputs("Error: ", stderr);
        std::fputs(error.what(), stderr);
        std::fputs("\n", stderr);
    }
    catch (...)
    {
        std::fputs("Error: unknown failure\n", stderr);
    }
    return exit_error;
}
