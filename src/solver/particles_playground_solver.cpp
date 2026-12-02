#include <solver/particles_playground_solver.h>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace
{
using nlohmann::json;

// Json keys. option_keys() returns all of them, so keep this list complete.
constexpr const char *key_project_name = "project_name";
constexpr const char *key_box_regions = "box_regions";
constexpr const char *key_name = "name";
constexpr const char *key_center = "center";
constexpr const char *key_dimensions = "dimensions";
constexpr const char *key_lower_limit = "lower_limit";
constexpr const char *key_upper_limit = "upper_limit";
constexpr const char *key_domain = "domain";

// A Real3 is written in json as {"x": 0.0, "y": 0.0, "z": 0.0}
Real3 read_real3(const json &j)
{
    Real3 v;
    v.x = j.at("x").get<Real>();
    v.y = j.at("y").get<Real>();
    v.z = j.at("z").get<Real>();
    return v;
}

// The name of a box is required, must be text, and must not be empty.
std::string read_box_name(const json &j)
{
    if (!j.contains(key_name))
    {
        throw std::runtime_error("the box has no \"name\"");
    }
    const json &name_json = j.at(key_name);
    if (!name_json.is_string())
    {
        throw std::runtime_error("\"name\" must be text");
    }
    auto name = name_json.get<std::string>();
    if (name.empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    return name;
}

PlaygroundSmartBoxDefinition read_box(const json &j)
{
    const std::string name = read_box_name(j);

    const bool has_center_form = j.contains(key_center) || j.contains(key_dimensions);
    const bool has_limits_form = j.contains(key_lower_limit) || j.contains(key_upper_limit);

    if (has_center_form == has_limits_form)
    {
        throw std::runtime_error("define the box either with \"center\" and \"dimensions\" "
                                 "or with \"lower_limit\" and \"upper_limit\"");
    }

    PlaygroundSmartBoxDefinition box;
    box.set_name(name);
    if (has_center_form)
    {
        box.set_center_and_dimensions(read_real3(j.at(key_center)),
                                      read_real3(j.at(key_dimensions)));
    }
    else
    {
        box.set_box_bounds(read_real3(j.at(key_lower_limit)), read_real3(j.at(key_upper_limit)));
    }
    return box;
}

// Reads the box_regions list. Box names must be unique, because other options (such as
// "domain") refer to a box by its name.
std::vector<PlaygroundSmartBoxDefinition> read_box_regions(const json &boxes_json)
{
    std::vector<PlaygroundSmartBoxDefinition> boxes;
    std::unordered_map<std::string, std::size_t> index_of_name;
    for (std::size_t i = 0; i < boxes_json.size(); ++i)
    {
        try
        {
            PlaygroundSmartBoxDefinition box = read_box(boxes_json[i]);
            const auto [existing, inserted] = index_of_name.emplace(box.get_name(), i);
            if (!inserted)
            {
                throw std::runtime_error("the name \"" + box.get_name() +
                                         "\" is already used by box_regions[" +
                                         std::to_string(existing->second) + "]");
            }
            boxes.push_back(std::move(box));
        }
        catch (const std::runtime_error &e)
        {
            throw std::runtime_error("box_regions[" + std::to_string(i) + "]: " + e.what());
        }
    }
    return boxes;
}

// The domain is given by the name of one of the box regions. The returned box is a copy of
// that box (it keeps the name).
PlaygroundSmartBoxDefinition read_domain(const json &domain_json,
                                         const std::vector<PlaygroundSmartBoxDefinition> &boxes)
{
    if (!domain_json.is_string())
    {
        throw std::runtime_error("domain: must be the name of a box in box_regions (text)");
    }
    const auto name = domain_json.get<std::string>();

    const auto found =
        std::find_if(boxes.begin(), boxes.end(), [&name](const PlaygroundSmartBoxDefinition &box)
                     { return box.get_name() == name; });
    if (found == boxes.end())
    {
        throw std::runtime_error("domain: there is no box named \"" + name + "\" in box_regions");
    }
    return *found;
}
} // namespace

void ParticlesPlaygroundSolver::read_configuration_file(const std::filesystem::path &json_path)
{
    std::ifstream file(json_path);
    if (!file.is_open())
    {
        throw std::runtime_error("Could not open configuration file: " + json_path.string());
    }

    const json options = json::parse(file);

    // Everything is read into local variables first and assigned at the end, so a
    // failure in the middle of the file leaves the solver untouched.
    auto new_project_name = options.at(key_project_name).get<std::string>();

    std::vector<PlaygroundSmartBoxDefinition> new_box_regions;
    if (options.contains(key_box_regions))
    {
        new_box_regions = read_box_regions(options.at(key_box_regions));
    }

    PlaygroundSmartBoxDefinition new_domain; // not defined unless "domain" is given
    if (options.contains(key_domain))
    {
        new_domain = read_domain(options.at(key_domain), new_box_regions);
    }

    project_name = std::move(new_project_name);
    box_regions = std::move(new_box_regions);
    domain = std::move(new_domain);
}

std::vector<std::string> ParticlesPlaygroundSolver::option_keys()
{
    return {
        key_project_name, key_box_regions, key_name,        key_center,
        key_dimensions,   key_lower_limit, key_upper_limit, key_domain,
    };
}
