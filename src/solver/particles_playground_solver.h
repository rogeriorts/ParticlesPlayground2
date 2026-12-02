#pragma once

#include <configuration/particles_playground_configuration.h>
#include <data/playground_smart_box_definition.h>
#include <filesystem>
#include <string>
#include <vector>

// Heart of the software. For now it only reads the configuration file.
class ParticlesPlaygroundSolver
{
  public:
    // Reads the configuration file (the json file written by the user).
    // The solver is changed only if the whole file is valid: on error it keeps the state it
    // had before the call.
    // Throws std::runtime_error if the file cannot be opened or a box region is invalid, and
    // nlohmann::json exceptions if it is malformed or a required key is missing.
    void read_configuration_file(const std::filesystem::path &json_path);

    // Takes the settings of a configuration that is already in memory (for example one being
    // edited in the user interface).
    void set_configuration(const ParticlesPlaygroundConfiguration &configuration);

    // Name of the project, read from the "project_name" key of the configuration file.
    [[nodiscard]] const std::string &get_project_name() const
    {
        return project_name;
    }

    // Box regions, read from the optional "box_regions" list of the configuration file.
    // Each box has a "name" and is defined either by "center" + "dimensions" or by
    // "lower_limit" + "upper_limit".
    [[nodiscard]] const std::vector<PlaygroundSmartBoxDefinition> &get_box_regions() const
    {
        return box_regions;
    }

    // The simulation domain, read from the optional "domain" key: the name of one of the box
    // regions. It is a copy of that box (with its name). Check has_domain() first: without a
    // "domain" key the returned box is not defined.
    [[nodiscard]] bool has_domain() const
    {
        return domain.get_is_defined();
    }
    [[nodiscard]] const PlaygroundSmartBoxDefinition &get_domain() const
    {
        return domain;
    }

  private:
    std::string project_name;
    std::vector<PlaygroundSmartBoxDefinition> box_regions;
    PlaygroundSmartBoxDefinition domain;
};
