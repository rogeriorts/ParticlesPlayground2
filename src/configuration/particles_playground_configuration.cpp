#include <configuration/particles_playground_configuration.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace
{
using nlohmann::json;
using nlohmann::ordered_json; // keeps the keys in the order they are written

// Json keys. option_keys() returns all of them, so keep this list complete.
constexpr const char *key_project_name = "project_name";
constexpr const char *key_box_regions = "box_regions";
constexpr const char *key_name = "name";
constexpr const char *key_center = "center";
constexpr const char *key_dimensions = "dimensions";
constexpr const char *key_lower_limit = "lower_limit";
constexpr const char *key_upper_limit = "upper_limit";
constexpr const char *key_geometries = "geometries";
constexpr const char *key_file = "file";
constexpr const char *key_maximum_edge_size = "maximum_edge_size";
constexpr const char *key_domain = "domain";
constexpr const char *key_box_region = "box_region";
// Project standard: inside an option, the settings that only change the 3D view are grouped
// in "visualization_settings"; the settings that affect the simulation are next to it.
constexpr const char *key_visualization_settings = "visualization_settings";
constexpr const char *key_ruler_divisions = "ruler_divisions";
constexpr const char *key_sources = "sources";
constexpr const char *key_volumetric_sources = "volumetric_sources";
constexpr const char *key_seed_point = "seed_point";
constexpr const char *seed_point_center = "center"; // the value "seed_point": "center"
constexpr const char *key_materials = "materials";
constexpr const char *key_fluid_materials = "fluid_materials";
constexpr const char *key_solid_materials = "solid_materials";
constexpr const char *key_density = "density";
constexpr const char *key_viscosity = "viscosity";

constexpr const char *key_particle_groups = "particle_groups";
constexpr const char *key_size = "size";
constexpr const char *key_kernel_factor = "kernel_factor";
constexpr const char *key_material = "material";
constexpr const char *key_particle_group = "particle_group";
constexpr const char *key_global_settings = "global_settings";
constexpr const char *key_gravity = "gravity";
constexpr const char *key_maximum_expected_velocity = "maximum_expected_velocity";
constexpr const char *key_kernel_type = "kernel_type";
constexpr const char *key_solver = "solver";
constexpr const char *key_simulation_time = "simulation_time";
constexpr const char *key_output_interval = "output_interval";
constexpr const char *key_run_mode = "run_mode";
constexpr const char *key_particles = "particles";
constexpr const char *key_opacity = "opacity";
constexpr const char *key_color_by = "color_by";
constexpr const char *key_color_component = "color_component";
constexpr const char *color_by_none = "none";

const char *materials_key_of(MaterialType type)
{
    return type == MaterialType::fluid ? key_fluid_materials : key_solid_materials;
}

std::string_view opacity_rule()
{
    return "particles: \"opacity\" must be a number from 0 (invisible) to 1 (opaque)";
}

std::string color_by_rule()
{
    std::string names;
    for (const QuantityInfo &info : quantity_table)
    {
        if (can_color_particles(info))
        {
            names += std::string(names.empty() ? "" : ", ") + "\"" + std::string(info.name) + "\"";
        }
    }
    return std::string(R"(particles: "color_by" must be ")") + color_by_none +
           "\" or a quantity saved on disk: " + names;
}

std::string_view color_component_rule()
{
    return R"(particles: "color_component" must be "magnitude", "x", "y" or "z")";
}

// The quantity saved on disk with this name
std::optional<Quantity> saved_quantity_named(const std::string &name)
{
    for (const QuantityInfo &info : quantity_table)
    {
        if (can_color_particles(info) && info.name == name)
        {
            return info.quantity;
        }
    }
    return std::nullopt;
}

std::string ruler_divisions_rule()
{
    return "domain: \"ruler_divisions\" must be a whole number from 1 to " +
           std::to_string(ParticlesPlaygroundConfiguration::max_ruler_divisions);
}

// The "visualization_settings" object of an option; empty when it is not given (every
// visualization setting has a default). `option` names the option in error messages.
nlohmann::json read_visualization_settings(const nlohmann::json &option_json,
                                           const std::string &option)
{
    if (!option_json.contains(key_visualization_settings))
    {
        return nlohmann::json::object();
    }
    const nlohmann::json &settings = option_json.at(key_visualization_settings);
    if (!settings.is_object())
    {
        throw std::runtime_error(option + ": \"visualization_settings\" must be written between "
                                          "braces, e.g. { \"ruler_divisions\": 10 }");
    }
    return settings;
}

// The options that MUST have visualization settings, with the default value of each setting.
// When a configuration file is read, the validation step complete_visualization_settings()
// adds every setting of this list that the file leaves out. Add new visualization settings
// here, and nowhere else.
struct VisualizationDefault
{
    std::string option;  // e.g. "domain"
    std::string setting; // e.g. "ruler_divisions"
    json value;          // the default value
};

const std::vector<VisualizationDefault> &visualization_defaults()
{
    static const std::vector<VisualizationDefault> defaults{
        {
            key_domain,
            key_ruler_divisions,
            json(ParticlesPlaygroundConfiguration::default_ruler_divisions),
        },
        {
            key_particles,
            key_opacity,
            json(ParticlesPlaygroundConfiguration::default_particles_opacity),
        },
        {
            key_particles,
            key_color_by,
            json(color_by_none),
        },
        {
            key_particles,
            key_color_component,
            json(std::string(color_component_name(ColorComponent::magnitude))),
        },
    };
    return defaults;
}

// Validation step, before reading: an option of visualization_defaults() that is in the file
// gets its "visualization_settings" with every setting it lacks, at its default value.
// Returns what was added, e.g. "domain > visualization_settings > ruler_divisions = 10".
// Options written the wrong way are left alone: reading them then gives the error message.
std::vector<std::string> complete_visualization_settings(json &options)
{
    std::vector<std::string> added;
    for (const VisualizationDefault &entry : visualization_defaults())
    {
        if (!options.contains(entry.option) || !options.at(entry.option).is_object())
        {
            continue; // not in the file (optional), or not an object (an error when read)
        }
        json &option_json = options.at(entry.option);
        if (!option_json.contains(key_visualization_settings))
        {
            option_json[key_visualization_settings] = json::object();
        }
        json &settings = option_json.at(key_visualization_settings);
        if (!settings.is_object() || settings.contains(entry.setting))
        {
            continue;
        }
        settings[entry.setting] = entry.value;
        added.push_back(entry.option + " > " + key_visualization_settings + " > " + entry.setting +
                        " = " + entry.value.dump());
    }
    return added;
}

// --- reading -----------------------------------------------------------------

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
    return name_json.get<std::string>(); // emptiness is checked by add_box_region
}

// A number that must be in the object
Real read_number(const json &j, const char *key)
{
    if (!j.contains(key))
    {
        throw std::runtime_error(std::string("\"") + key + "\" is missing");
    }
    if (!j.at(key).is_number())
    {
        throw std::runtime_error(std::string("\"") + key + "\" must be a number");
    }
    return j.at(key).get<Real>();
}

// The gravity: { "x": 0.0, "y": -9.81, "z": 0.0 }, all three numbers. Whether they are finite
// is checked by set_gravity.
Real3 read_gravity(const json &j)
{
    if (!j.is_object())
    {
        throw std::runtime_error(
            R"(gravity: must be written as { "x": 0.0, "y": -9.81, "z": 0.0 } (m/s2))");
    }
    try
    {
        Real3 gravity;
        gravity.x = read_number(j, "x");
        gravity.y = read_number(j, "y");
        gravity.z = read_number(j, "z");
        return gravity;
    }
    catch (const std::runtime_error &e)
    {
        throw std::runtime_error(std::string("gravity: ") + e.what());
    }
}

// A material: { "name": ..., "density": ..., and for a fluid "viscosity" }. The ranges are
// checked by the setters.
MaterialDefinition read_material(const json &j, MaterialType type)
{
    if (!j.is_object())
    {
        throw std::runtime_error("a material is written between braces { ... }");
    }
    MaterialDefinition material(type);
    if (!j.contains(key_name))
    {
        throw std::runtime_error("the material has no \"name\"");
    }
    if (!j.at(key_name).is_string())
    {
        throw std::runtime_error("\"name\" must be text");
    }
    material.set_name(j.at(key_name).get<std::string>());
    material.set_density(read_number(j, key_density));
    if (type == MaterialType::fluid)
    {
        material.set_viscosity(read_number(j, key_viscosity));
    }
    else if (j.contains(key_viscosity))
    {
        throw std::runtime_error("a solid material has no \"viscosity\" (a fluid has)");
    }
    return material;
}

ordered_json write_material(const MaterialDefinition &material)
{
    ordered_json j;
    j[key_name] = material.get_name();
    j[key_density] = material.get_density();
    if (material.get_type() == MaterialType::fluid)
    {
        j[key_viscosity] = material.get_viscosity();
    }
    return j;
}

// A geometry: { "name": ..., "file": "<path of an STL file>", "maximum_edge_size": ... }, the
// last one optional.
GeometryDefinition read_geometry(const json &j)
{
    if (!j.is_object())
    {
        throw std::runtime_error("a geometry is written between braces { ... }");
    }
    GeometryDefinition geometry;
    for (const char *key : {key_name, key_file})
    {
        if (!j.contains(key))
        {
            throw std::runtime_error("\"" + std::string(key) + "\" is missing");
        }
        if (!j.at(key).is_string())
        {
            throw std::runtime_error("\"" + std::string(key) + "\" must be text");
        }
    }
    geometry.set_name(j.at(key_name).get<std::string>());
    geometry.set_file(j.at(key_file).get<std::string>());
    if (j.contains(key_maximum_edge_size))
    {
        geometry.set_maximum_edge_size(read_number(j, key_maximum_edge_size));
    }
    return geometry;
}

// A particle group: { "name": ..., "size": ..., "kernel_factor": ..., "material": ... }. That the
// material exists is checked by add_particle_group.
ParticleGroupDefinition read_particle_group(const json &j)
{
    if (!j.is_object())
    {
        throw std::runtime_error("a particle group is written between braces { ... }");
    }
    ParticleGroupDefinition group;
    if (!j.contains(key_name))
    {
        throw std::runtime_error("the particle group has no \"name\"");
    }
    if (!j.at(key_name).is_string())
    {
        throw std::runtime_error("\"name\" must be text");
    }
    group.set_name(j.at(key_name).get<std::string>());
    group.set_size(read_number(j, key_size));
    group.set_kernel_factor(read_number(j, key_kernel_factor));
    if (!j.contains(key_material))
    {
        throw std::runtime_error("\"material\" is missing");
    }
    if (!j.at(key_material).is_string())
    {
        throw std::runtime_error("\"material\" must be the name of a material (text)");
    }
    group.set_material(j.at(key_material).get<std::string>());
    return group;
}

ordered_json write_particle_group(const ParticleGroupDefinition &group)
{
    ordered_json j;
    j[key_name] = group.get_name();
    j[key_size] = group.get_size();
    j[key_kernel_factor] = group.get_kernel_factor();
    j[key_material] = group.get_material();
    return j;
}

// A volumetric source: { "name": ..., "box_region": ..., "seed_point": "center" or {x, y, z} }.
// "seed_point" may be left out: the center. Whether the box exists and the seed point is inside
// it is checked by add_volumetric_source.
VolumetricSource read_volumetric_source(const json &j)
{
    if (!j.is_object())
    {
        throw std::runtime_error("a volumetric source is written between braces { ... }");
    }
    VolumetricSource source;
    if (!j.contains(key_name))
    {
        throw std::runtime_error("the source has no \"name\"");
    }
    if (!j.at(key_name).is_string())
    {
        throw std::runtime_error("\"name\" must be text");
    }
    source.set_name(j.at(key_name).get<std::string>());

    if (!j.contains(key_particle_group))
    {
        throw std::runtime_error("\"particle_group\" is missing");
    }
    if (!j.at(key_particle_group).is_string())
    {
        throw std::runtime_error("\"particle_group\" must be the name of a particle group (text)");
    }
    source.set_particle_group(j.at(key_particle_group).get<std::string>());

    if (!j.contains(key_box_region))
    {
        throw std::runtime_error("\"box_region\" is missing");
    }
    if (!j.at(key_box_region).is_string())
    {
        throw std::runtime_error("\"box_region\" must be the name of a box in box_regions (text)");
    }
    source.set_box_region(j.at(key_box_region).get<std::string>());

    if (j.contains(key_seed_point))
    {
        const json &seed = j.at(key_seed_point);
        if (seed.is_string() && seed.get<std::string>() == seed_point_center)
        {
            source.set_seed_point_at_center();
        }
        else if (seed.is_object())
        {
            source.set_custom_seed_point(read_real3(seed));
        }
        else
        {
            throw std::runtime_error(
                R"("seed_point" must be "center" or a point { "x": 0.0, "y": 0.0, "z": 0.0 })");
        }
    }
    return source;
}

PlaygroundSmartBoxDefinition read_box(const json &j)
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(read_box_name(j));

    const bool has_center_form = j.contains(key_center) || j.contains(key_dimensions);
    const bool has_limits_form = j.contains(key_lower_limit) || j.contains(key_upper_limit);
    if (has_center_form == has_limits_form)
    {
        throw std::runtime_error("define the box either with \"center\" and \"dimensions\" "
                                 "or with \"lower_limit\" and \"upper_limit\"");
    }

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

// True when the point is inside the box or on its faces
bool is_inside(const Real3 &point, const PlaygroundSmartBoxDefinition &box)
{
    const Real3 lower = box.get_box_lower_bounds();
    const Real3 upper = box.get_box_upper_bounds();
    return point.x >= lower.x && point.x <= upper.x && point.y >= lower.y && point.y <= upper.y &&
           point.z >= lower.z && point.z <= upper.z;
}

// --- describing (for the read report) -----------------------------------------

// "(-0.02, 0, 1.5)": up to 6 significant digits, always with a dot
std::string describe_real3(const Real3 &v)
{
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::setprecision(6) << '(' << v.x << ", " << v.y << ", " << v.z << ')';
    return text.str();
}

// "1000", "0.001", "2e+11": up to 6 significant digits, always with a dot
std::string describe_number(Real value)
{
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::setprecision(6) << value;
    return text.str();
}

// The box as it is written in the file: "center (...), dimensions (...)" or
// "lower_limit (...), upper_limit (...)"
std::string describe_box(const PlaygroundSmartBoxDefinition &box)
{
    if (box.get_definition_mode() == BoxDefinitionMode::center_and_dimensions)
    {
        return std::string(key_center) + " " + describe_real3(box.get_box_center()) + ", " +
               key_dimensions + " " + describe_real3(box.get_box_dimensions());
    }
    return std::string(key_lower_limit) + " " + describe_real3(box.get_box_lower_bounds()) + ", " +
           key_upper_limit + " " + describe_real3(box.get_box_upper_bounds());
}

// --- writing -----------------------------------------------------------------

ordered_json write_real3(const Real3 &v)
{
    ordered_json j;
    j["x"] = v.x;
    j["y"] = v.y;
    j["z"] = v.z;
    return j;
}

ordered_json write_box(const PlaygroundSmartBoxDefinition &box)
{
    ordered_json j;
    j[key_name] = box.get_name();
    if (box.get_definition_mode() == BoxDefinitionMode::center_and_dimensions)
    {
        j[key_center] = write_real3(box.get_box_center());
        j[key_dimensions] = write_real3(box.get_box_dimensions());
    }
    else
    {
        j[key_lower_limit] = write_real3(box.get_box_lower_bounds());
        j[key_upper_limit] = write_real3(box.get_box_upper_bounds());
    }
    return j;
}
} // namespace

// --- reading and writing files -------------------------------------------------

ParticlesPlaygroundConfiguration
ParticlesPlaygroundConfiguration::read_file(const std::filesystem::path &json_path)
{
    std::vector<std::string> added_defaults;
    return read_file(json_path, added_defaults);
}

std::vector<std::string> ParticlesPlaygroundConfiguration::options_with_visualization_settings()
{
    std::vector<std::string> options;
    for (const VisualizationDefault &entry : visualization_defaults())
    {
        if (std::find(options.begin(), options.end(), entry.option) == options.end())
        {
            options.push_back(entry.option);
        }
    }
    return options;
}

ParticlesPlaygroundConfiguration
ParticlesPlaygroundConfiguration::read_file(const std::filesystem::path &json_path,
                                            std::vector<std::string> &added_defaults)
{
    ConfigurationReadReport report;
    ParticlesPlaygroundConfiguration configuration = read_file(json_path, report);
    added_defaults = std::move(report.added_defaults); // only when the whole file was read
    return configuration;
}

ParticlesPlaygroundConfiguration
ParticlesPlaygroundConfiguration::read_file(const std::filesystem::path &json_path,
                                            ConfigurationReadReport &report)
{
    report = ConfigurationReadReport{};
    report.file = json_path.string();
    // Records a wrong key in the report, then stops the reading with that message
    const auto fail = [&report](int depth, const std::string &key, const std::string &message)
    {
        report.keys.push_back({depth, key, KeyStatus::error, message});
        throw std::runtime_error(message);
    };

    try
    {
        // --- step 1: the file is there and is valid json ---------------------------
        std::ifstream file(json_path);
        if (!file.is_open())
        {
            throw std::runtime_error("Could not open configuration file: " + json_path.string());
        }
        json options = json::parse(file);
        report.file_read = true;

        // --- validation: the options that must have visualization settings get the missing
        // ones, with their default values ------------------------------------------------
        std::vector<std::string> options_without_settings;
        for (const std::string &option : options_with_visualization_settings())
        {
            if (options.contains(option) && options.at(option).is_object() &&
                !options.at(option).contains(key_visualization_settings))
            {
                options_without_settings.push_back(option);
            }
        }
        report.added_defaults = complete_visualization_settings(options);
        const auto was_added = [&report](const std::string &option, const std::string &setting)
        {
            const std::string prefix =
                option + " > " + key_visualization_settings + " > " + setting + " = ";
            return std::any_of(report.added_defaults.begin(), report.added_defaults.end(),
                               [&prefix](const std::string &line)
                               { return line.rfind(prefix, 0) == 0; });
        };

        // --- step 2: every key, in the order of the project tree --------------------
        ParticlesPlaygroundConfiguration configuration;

        if (!options.contains(key_project_name))
        {
            fail(0, key_project_name,
                 "\"project_name\" is missing: every configuration file needs one");
        }
        if (!options.at(key_project_name).is_string())
        {
            fail(0, key_project_name, "\"project_name\" must be text");
        }
        configuration.set_project_name(options.at(key_project_name).get<std::string>());
        report.keys.push_back({
            0,
            key_project_name,
            KeyStatus::found,
            "\"" + configuration.get_project_name() + "\"",
        });

        // gravity was a top-level key before it moved into global_settings
        if (options.contains(key_gravity))
        {
            fail(0, key_gravity,
                 "gravity: now goes inside \"global_settings\": { \"global_settings\": { "
                 "\"gravity\": { \"x\": 0.0, \"y\": -9.81, \"z\": 0.0 } } }");
        }
        if (options.contains(key_global_settings))
        {
            const json &settings_json = options.at(key_global_settings);
            if (!settings_json.is_object())
            {
                fail(0, key_global_settings,
                     R"(global_settings: must be written as { "gravity": { ... }, )"
                     R"("maximum_expected_velocity": 1.0, "kernel_type": "wendland" })");
            }
            report.keys.push_back({0, key_global_settings, KeyStatus::found, ""});

            if (settings_json.contains(key_gravity))
            {
                try
                {
                    configuration.set_gravity(read_gravity(settings_json.at(key_gravity)));
                }
                catch (const std::runtime_error &e)
                {
                    fail(1, key_gravity, std::string("global_settings > ") + e.what());
                }
            }
            report.keys.push_back({
                1,
                key_gravity,
                settings_json.contains(key_gravity) ? KeyStatus::found : KeyStatus::not_in_file,
                describe_real3(configuration.get_gravity()) + " m/s2" +
                    (settings_json.contains(key_gravity) ? "" : " (default)"),
            });

            if (settings_json.contains(key_maximum_expected_velocity))
            {
                const json &velocity_json = settings_json.at(key_maximum_expected_velocity);
                if (!velocity_json.is_number())
                {
                    fail(1, key_maximum_expected_velocity,
                         "global_settings: \"maximum_expected_velocity\" must be a number (m/s)");
                }
                try
                {
                    configuration.set_maximum_expected_velocity(velocity_json.get<Real>());
                }
                catch (const std::runtime_error &e)
                {
                    fail(1, key_maximum_expected_velocity, e.what());
                }
            }
            const bool has_velocity = settings_json.contains(key_maximum_expected_velocity);
            report.keys.push_back({
                1,
                key_maximum_expected_velocity,
                has_velocity ? KeyStatus::found : KeyStatus::not_in_file,
                describe_number(configuration.get_maximum_expected_velocity()) + " m/s" +
                    (has_velocity ? "" : " (default)"),
            });

            if (settings_json.contains(key_kernel_type))
            {
                const json &kernel_json = settings_json.at(key_kernel_type);
                const auto type = kernel_json.is_string()
                                      ? kernel_type_from_name(kernel_json.get<std::string>())
                                      : std::nullopt;
                if (type.has_value())
                {
                    configuration.set_kernel_type(*type);
                }
                else
                {
                    fail(1, key_kernel_type,
                         R"(global_settings: "kernel_type" must be "wendland" or "quintic")");
                }
            }
            const bool has_kernel = settings_json.contains(key_kernel_type);
            report.keys.push_back({
                1,
                key_kernel_type,
                has_kernel ? KeyStatus::found : KeyStatus::not_in_file,
                "\"" + std::string(kernel_type_name(configuration.get_kernel_type())) + "\"" +
                    (has_kernel ? "" : " (default)"),
            });
        }
        else
        {
            report.keys.push_back({
                0,
                key_global_settings,
                KeyStatus::not_in_file,
                "default values: gravity " + describe_real3(configuration.get_gravity()) +
                    " m/s2, maximum_expected_velocity " +
                    describe_number(configuration.get_maximum_expected_velocity()) +
                    " m/s, kernel_type \"" +
                    std::string(kernel_type_name(configuration.get_kernel_type())) + "\"",
            });
        }

        if (options.contains(key_box_regions))
        {
            const json &boxes_json = options.at(key_box_regions);
            if (!boxes_json.is_array())
            {
                fail(0, key_box_regions, "\"box_regions\" must be a list: [ { ... }, { ... } ]");
            }
            report.keys.push_back({
                0,
                key_box_regions,
                KeyStatus::found,
                std::to_string(boxes_json.size()) +
                    (boxes_json.size() == 1 ? " box region" : " box regions"),
            });
            for (std::size_t i = 0; i < boxes_json.size(); ++i)
            {
                const json &box_json = boxes_json.at(i);
                std::string label = "[" + std::to_string(i) + "]";
                if (box_json.is_object() && box_json.contains(key_name) &&
                    box_json.at(key_name).is_string())
                {
                    label += " " + box_json.at(key_name).get<std::string>();
                }
                try
                {
                    PlaygroundSmartBoxDefinition const box = read_box(box_json);
                    configuration.add_box_region(box);
                    report.keys.push_back({1, label, KeyStatus::found, describe_box(box)});
                }
                catch (const std::exception &e)
                {
                    fail(1, label, "box_regions[" + std::to_string(i) + "]: " + e.what());
                }
            }
        }
        else
        {
            report.keys.push_back(
                {0, key_box_regions, KeyStatus::not_in_file, "optional: no box regions"});
        }

        if (options.contains(key_geometries))
        {
            const json &geometries_json = options.at(key_geometries);
            if (!geometries_json.is_array())
            {
                fail(0, key_geometries, "\"geometries\" must be a list: [ { ... }, { ... } ]");
            }
            report.keys.push_back({
                0,
                key_geometries,
                KeyStatus::found,
                std::to_string(geometries_json.size()) +
                    (geometries_json.size() == 1 ? " geometry" : " geometries"),
            });
            for (std::size_t i = 0; i < geometries_json.size(); ++i)
            {
                const json &geometry_json = geometries_json.at(i);
                std::string label = "[" + std::to_string(i) + "]";
                if (geometry_json.is_object() && geometry_json.contains(key_name) &&
                    geometry_json.at(key_name).is_string())
                {
                    label += " " + geometry_json.at(key_name).get<std::string>();
                }
                try
                {
                    configuration.add_geometry(read_geometry(geometry_json));
                }
                catch (const std::exception &e)
                {
                    fail(1, label,
                         "geometries[" + std::to_string(i) + "]: " + std::string(e.what()));
                }
                report.keys.push_back({1, label, KeyStatus::found, ""});
                report.keys.push_back({
                    2,
                    key_file,
                    KeyStatus::found,
                    "\"" + configuration.get_geometries().back().get_file() + "\"",
                });
                const auto edge = configuration.get_geometries().back().get_maximum_edge_size();
                report.keys.push_back({
                    2,
                    key_maximum_edge_size,
                    edge.has_value() ? KeyStatus::found : KeyStatus::not_in_file,
                    edge.has_value() ? describe_number(*edge) + " m"
                                     : std::string("optional: the largest edge of the file"),
                });
            }
        }
        else
        {
            report.keys.push_back(
                {0, key_geometries, KeyStatus::not_in_file, "optional: no geometries"});
        }

        if (options.contains(key_materials))
        {
            const json &materials_json = options.at(key_materials);
            if (!materials_json.is_object())
            {
                fail(
                    0, key_materials,
                    R"(materials: must be written as { "fluid_materials": [ ... ], "solid_materials": [ ... ] })");
            }
            report.keys.push_back({0, key_materials, KeyStatus::found, ""});
            for (const MaterialType type : {MaterialType::fluid, MaterialType::solid})
            {
                const char *list_key = materials_key_of(type);
                const std::string kind_name = type == MaterialType::fluid ? "fluid" : "solid";
                if (!materials_json.contains(list_key))
                {
                    report.keys.push_back({
                        1,
                        list_key,
                        KeyStatus::not_in_file,
                        "optional: no " + kind_name + " materials",
                    });
                    continue;
                }
                const json &list = materials_json.at(list_key);
                if (!list.is_array())
                {
                    fail(1, list_key,
                         std::string("materials: \"") + list_key +
                             "\" must be a list: [ { ... }, { ... } ]");
                }
                report.keys.push_back({
                    1,
                    list_key,
                    KeyStatus::found,
                    std::to_string(list.size()) + " " + kind_name +
                        (list.size() == 1 ? " material" : " materials"),
                });
                for (std::size_t i = 0; i < list.size(); ++i)
                {
                    const json &material_json = list.at(i);
                    std::string label = "[" + std::to_string(i) + "]";
                    if (material_json.is_object() && material_json.contains(key_name) &&
                        material_json.at(key_name).is_string())
                    {
                        label += " " + material_json.at(key_name).get<std::string>();
                    }
                    try
                    {
                        configuration.add_material(read_material(material_json, type));
                    }
                    catch (const std::exception &e)
                    {
                        fail(2, label,
                             std::string("materials > ") + list_key + "[" + std::to_string(i) +
                                 "]: " + e.what());
                    }
                    const MaterialDefinition &material = configuration.get_materials(type).back();
                    report.keys.push_back({2, label, KeyStatus::found, ""});
                    report.keys.push_back({
                        3,
                        key_density,
                        KeyStatus::found,
                        describe_number(material.get_density()) + " kg/m3",
                    });
                    if (type == MaterialType::fluid)
                    {
                        report.keys.push_back({
                            3,
                            key_viscosity,
                            KeyStatus::found,
                            describe_number(material.get_viscosity()) + " Pa s",
                        });
                    }
                }
            }
        }
        else
        {
            report.keys.push_back(
                {0, key_materials, KeyStatus::not_in_file, "optional: no materials"});
        }

        if (options.contains(key_particle_groups))
        {
            const json &groups_json = options.at(key_particle_groups);
            if (!groups_json.is_array())
            {
                fail(0, key_particle_groups,
                     "\"particle_groups\" must be a list: [ { ... }, { ... } ]");
            }
            report.keys.push_back({
                0,
                key_particle_groups,
                KeyStatus::found,
                std::to_string(groups_json.size()) +
                    (groups_json.size() == 1 ? " particle group" : " particle groups"),
            });
            for (std::size_t i = 0; i < groups_json.size(); ++i)
            {
                const json &group_json = groups_json.at(i);
                std::string label = "[" + std::to_string(i) + "]";
                if (group_json.is_object() && group_json.contains(key_name) &&
                    group_json.at(key_name).is_string())
                {
                    label += " " + group_json.at(key_name).get<std::string>();
                }
                try
                {
                    configuration.add_particle_group(read_particle_group(group_json));
                }
                catch (const std::exception &e)
                {
                    fail(1, label,
                         "particle_groups[" + std::to_string(i) + "]: " + std::string(e.what()));
                }
                const ParticleGroupDefinition &group = configuration.get_particle_groups().back();
                const auto material = configuration.find_material(group.get_material());
                const std::string type =
                    material.has_value() && material->first == MaterialType::solid ? "solid"
                                                                                   : "fluid";
                report.keys.push_back({1, label, KeyStatus::found, ""});
                report.keys.push_back(
                    {2, key_size, KeyStatus::found, describe_number(group.get_size()) + " m"});
                report.keys.push_back({
                    2,
                    key_kernel_factor,
                    KeyStatus::found,
                    describe_number(group.get_kernel_factor()) + " (smoothing length " +
                        describe_number(group.get_smoothing_length()) + " m)",
                });
                report.keys.push_back({
                    2,
                    key_material,
                    KeyStatus::found,
                    "\"" + group.get_material() + "\" (" + type + ")",
                });
            }
        }
        else
        {
            report.keys.push_back(
                {0, key_particle_groups, KeyStatus::not_in_file, "optional: no particle groups"});
        }

        if (options.contains(key_sources))
        {
            const json &sources_json = options.at(key_sources);
            if (!sources_json.is_object())
            {
                fail(0, key_sources,
                     R"(sources: must be written as { "volumetric_sources": [ ... ] })");
            }
            report.keys.push_back({0, key_sources, KeyStatus::found, ""});
            if (sources_json.contains(key_volumetric_sources))
            {
                const json &list = sources_json.at(key_volumetric_sources);
                if (!list.is_array())
                {
                    fail(1, key_volumetric_sources,
                         "sources: \"volumetric_sources\" must be a list: [ { ... }, { ... } ]");
                }
                report.keys.push_back({
                    1,
                    key_volumetric_sources,
                    KeyStatus::found,
                    std::to_string(list.size()) +
                        (list.size() == 1 ? " volumetric source" : " volumetric sources"),
                });
                for (std::size_t i = 0; i < list.size(); ++i)
                {
                    const json &source_json = list.at(i);
                    std::string label = "[" + std::to_string(i) + "]";
                    if (source_json.is_object() && source_json.contains(key_name) &&
                        source_json.at(key_name).is_string())
                    {
                        label += " " + source_json.at(key_name).get<std::string>();
                    }
                    try
                    {
                        configuration.add_volumetric_source(read_volumetric_source(source_json));
                    }
                    catch (const std::exception &e)
                    {
                        fail(2, label,
                             "sources > volumetric_sources[" + std::to_string(i) +
                                 "]: " + e.what());
                    }
                    const VolumetricSource &source = configuration.get_volumetric_sources().back();
                    const std::string seed = describe_real3(configuration.get_seed_point(i));
                    report.keys.push_back({2, label, KeyStatus::found, ""});
                    report.keys.push_back({
                        3,
                        key_particle_group,
                        KeyStatus::found,
                        "\"" + source.get_particle_group() + "\"",
                    });
                    report.keys.push_back({
                        3,
                        key_box_region,
                        KeyStatus::found,
                        "\"" + source.get_box_region() + "\"",
                    });
                    if (!source_json.contains(key_seed_point))
                    {
                        report.keys.push_back({
                            3,
                            key_seed_point,
                            KeyStatus::not_in_file,
                            "center of the box region " + seed + " (default)",
                        });
                    }
                    else if (source.get_seed_point_mode() == SeedPointMode::center)
                    {
                        report.keys.push_back({
                            3,
                            key_seed_point,
                            KeyStatus::found,
                            "center of the box region " + seed,
                        });
                    }
                    else
                    {
                        report.keys.push_back(
                            {3, key_seed_point, KeyStatus::found, "custom point " + seed});
                    }
                }
            }
            else
            {
                report.keys.push_back({
                    1,
                    key_volumetric_sources,
                    KeyStatus::not_in_file,
                    "optional: no volumetric sources",
                });
            }
        }
        else
        {
            report.keys.push_back({0, key_sources, KeyStatus::not_in_file, "optional: no sources"});
        }

        if (options.contains(key_domain))
        {
            const json &domain_json = options.at(key_domain);
            if (!domain_json.is_object())
            {
                fail(0, key_domain, R"(domain: must be written as { "box_region": "<box name>" })");
            }
            report.keys.push_back({0, key_domain, KeyStatus::found, ""});
            if (!domain_json.contains(key_box_region))
            {
                fail(1, key_box_region, "domain: \"box_region\" is missing");
            }
            const json &box_region_json = domain_json.at(key_box_region);
            if (!box_region_json.is_string())
            {
                fail(1, key_box_region,
                     "domain: \"box_region\" must be the name of a box in box_regions (text)");
            }
            try
            {
                configuration.set_domain_name(box_region_json.get<std::string>());
            }
            catch (const std::runtime_error &e)
            {
                fail(1, key_box_region, e.what());
            }
            report.keys.push_back({
                1,
                key_box_region,
                KeyStatus::found,
                "\"" + configuration.get_domain_name() + "\"",
            });

            // Settings that only change the 3D view are in "visualization_settings"
            if (domain_json.contains(key_ruler_divisions))
            {
                fail(1, key_ruler_divisions,
                     "domain: \"ruler_divisions\" only changes the 3D view, so it goes inside "
                     "\"visualization_settings\": { \"visualization_settings\": { "
                     "\"ruler_divisions\": 10 } }");
            }
            json visualization;
            try
            {
                visualization = read_visualization_settings(domain_json, key_domain);
            }
            catch (const std::runtime_error &e)
            {
                fail(1, key_visualization_settings, e.what());
            }
            const bool settings_added =
                std::find(options_without_settings.begin(), options_without_settings.end(),
                          key_domain) != options_without_settings.end();
            report.keys.push_back({
                1,
                key_visualization_settings,
                settings_added ? KeyStatus::added : KeyStatus::found,
                settings_added ? "was missing: added with default values" : "",
            });

            const json &divisions_json = visualization.at(key_ruler_divisions);
            if (!divisions_json.is_number_integer() || divisions_json.get<long long>() < 1 ||
                divisions_json.get<long long>() > max_ruler_divisions)
            {
                fail(2, key_ruler_divisions, ruler_divisions_rule());
            }
            configuration.set_domain_ruler_divisions(divisions_json.get<int>());
            const bool divisions_added = was_added(key_domain, key_ruler_divisions);
            report.keys.push_back({
                2,
                key_ruler_divisions,
                divisions_added ? KeyStatus::added : KeyStatus::found,
                divisions_json.dump() + (divisions_added ? " (default)" : ""),
            });
        }
        else
        {
            report.keys.push_back({0, key_domain, KeyStatus::not_in_file, "optional: no domain"});
        }

        if (options.contains(key_solver))
        {
            const json &solver_json = options.at(key_solver);
            if (!solver_json.is_object())
            {
                fail(0, key_solver,
                     R"(solver: must be written as { "simulation_time": 1.0, )"
                     R"("output_interval": 0.01, "run_mode": "gpu" })");
            }
            report.keys.push_back({0, key_solver, KeyStatus::found, ""});

            // simulation_time and output_interval: optional numbers in s, greater than 0
            const auto read_time = [&](const char *key,
                                       void (ParticlesPlaygroundConfiguration::*set)(Real),
                                       Real (ParticlesPlaygroundConfiguration::*get)() const)
            {
                const bool has_key = solver_json.contains(key);
                if (has_key)
                {
                    const json &value_json = solver_json.at(key);
                    if (!value_json.is_number())
                    {
                        fail(1, key, std::string("solver: \"") + key + "\" must be a number (s)");
                    }
                    try
                    {
                        (configuration.*set)(value_json.get<Real>());
                    }
                    catch (const std::runtime_error &e)
                    {
                        fail(1, key, e.what());
                    }
                }
                report.keys.push_back({
                    1,
                    key,
                    has_key ? KeyStatus::found : KeyStatus::not_in_file,
                    describe_number((configuration.*get)()) + " s" + (has_key ? "" : " (default)"),
                });
            };
            read_time(key_simulation_time, &ParticlesPlaygroundConfiguration::set_simulation_time,
                      &ParticlesPlaygroundConfiguration::get_simulation_time);
            read_time(key_output_interval, &ParticlesPlaygroundConfiguration::set_output_interval,
                      &ParticlesPlaygroundConfiguration::get_output_interval);

            // run_mode: "gpu" or "cpu"
            const bool has_run_mode = solver_json.contains(key_run_mode);
            if (has_run_mode)
            {
                const json &mode_json = solver_json.at(key_run_mode);
                const auto mode = mode_json.is_string()
                                      ? run_mode_from_name(mode_json.get<std::string>())
                                      : std::nullopt;
                if (mode.has_value())
                {
                    configuration.set_run_mode(*mode);
                }
                else
                {
                    fail(1, key_run_mode, R"(solver: "run_mode" must be "gpu" or "cpu")");
                }
            }
            report.keys.push_back({
                1,
                key_run_mode,
                has_run_mode ? KeyStatus::found : KeyStatus::not_in_file,
                "\"" + std::string(run_mode_name(configuration.get_run_mode())) + "\"" +
                    (has_run_mode ? "" : " (default)"),
            });
        }
        else
        {
            report.keys.push_back({
                0,
                key_solver,
                KeyStatus::not_in_file,
                "default values: simulation_time " +
                    describe_number(configuration.get_simulation_time()) + " s, output_interval " +
                    describe_number(configuration.get_output_interval()) + " s, run_mode \"" +
                    std::string(run_mode_name(configuration.get_run_mode())) + "\"",
            });
        }

        if (options.contains(key_particles))
        {
            const json &particles_json = options.at(key_particles);
            if (!particles_json.is_object())
            {
                fail(0, key_particles,
                     R"(particles: must be written as { "visualization_settings": )"
                     R"({ "opacity": 1.0 } })");
            }
            report.keys.push_back({0, key_particles, KeyStatus::found, ""});

            // Its only settings change the 3D view: they are in "visualization_settings"
            if (particles_json.contains(key_opacity))
            {
                fail(1, key_opacity,
                     "particles: \"opacity\" only changes the 3D view, so it goes inside "
                     "\"visualization_settings\": { \"visualization_settings\": { "
                     "\"opacity\": 1.0 } }");
            }
            json visualization;
            try
            {
                visualization = read_visualization_settings(particles_json, key_particles);
            }
            catch (const std::runtime_error &e)
            {
                fail(1, key_visualization_settings, e.what());
            }
            const bool settings_added =
                std::find(options_without_settings.begin(), options_without_settings.end(),
                          key_particles) != options_without_settings.end();
            report.keys.push_back({
                1,
                key_visualization_settings,
                settings_added ? KeyStatus::added : KeyStatus::found,
                settings_added ? "was missing: added with default values" : "",
            });

            const json &opacity_json = visualization.at(key_opacity);
            if (!opacity_json.is_number())
            {
                fail(2, key_opacity, std::string(opacity_rule()));
            }
            try
            {
                configuration.set_particles_opacity(opacity_json.get<Real>());
            }
            catch (const std::runtime_error &e)
            {
                fail(2, key_opacity, e.what());
            }
            const bool opacity_added = was_added(key_particles, key_opacity);
            report.keys.push_back({
                2,
                key_opacity,
                opacity_added ? KeyStatus::added : KeyStatus::found,
                describe_number(configuration.get_particles_opacity()) +
                    (opacity_added ? " (default)" : ""),
            });

            // color_by: "none" or a quantity saved on disk; color_component: of a vector
            const json &color_by_json = visualization.at(key_color_by);
            if (!color_by_json.is_string())
            {
                fail(2, key_color_by, color_by_rule());
            }
            ParticleColoring coloring;
            if (color_by_json.get<std::string>() != color_by_none)
            {
                coloring.quantity = saved_quantity_named(color_by_json.get<std::string>());
                if (!coloring.quantity.has_value())
                {
                    fail(2, key_color_by, color_by_rule());
                }
            }
            const bool color_by_added = was_added(key_particles, key_color_by);
            report.keys.push_back({
                2,
                key_color_by,
                color_by_added ? KeyStatus::added : KeyStatus::found,
                color_by_json.dump() + (coloring.quantity.has_value() ? "" : " (one solid color)") +
                    (color_by_added ? " (default)" : ""),
            });

            const json &component_json = visualization.at(key_color_component);
            const auto component =
                component_json.is_string()
                    ? color_component_from_name(component_json.get<std::string>())
                    : std::nullopt;
            if (!component.has_value())
            {
                fail(2, key_color_component, std::string(color_component_rule()));
            }
            coloring.component = component.value_or(ColorComponent::magnitude);
            const bool component_used =
                coloring.quantity.has_value() &&
                info_of(*coloring.quantity).data_type == QuantityDataType::real3;
            configuration.set_particles_coloring(coloring);
            const bool component_added = was_added(key_particles, key_color_component);
            report.keys.push_back({
                2,
                key_color_component,
                component_added ? KeyStatus::added : KeyStatus::found,
                component_json.dump() + (component_used ? "" : " (not used)") +
                    (component_added ? " (default)" : ""),
            });
        }
        else
        {
            report.keys.push_back({
                0,
                key_particles,
                KeyStatus::not_in_file,
                "default values: visualization_settings > opacity " +
                    describe_number(configuration.get_particles_opacity()) + ", color_by \"" +
                    color_by_none + R"(", color_component "magnitude")",
            });
        }

        return configuration;
    }
    catch (const std::exception &e)
    {
        report.error = e.what();
        throw;
    }
}

void ParticlesPlaygroundConfiguration::write_file(const std::filesystem::path &json_path) const
{
    // Each top-level option that has something to write, then all of them in the fixed order
    // of top_level_keys() (the order of the project tree)
    std::vector<std::pair<std::string, ordered_json>> options;
    options.emplace_back(key_project_name, project_name);
    if (has_domain())
    {
        ordered_json domain;
        domain[key_box_region] = domain_name;
        ordered_json visualization;
        visualization[key_ruler_divisions] = domain_ruler_divisions;
        domain[key_visualization_settings] = std::move(visualization);
        options.emplace_back(key_domain, std::move(domain));
    }
    if (!box_regions.empty())
    {
        ordered_json boxes = ordered_json::array();
        for (const PlaygroundSmartBoxDefinition &box : box_regions)
        {
            boxes.push_back(write_box(box));
        }
        options.emplace_back(key_box_regions, std::move(boxes));
    }
    if (!geometries.empty())
    {
        ordered_json list = ordered_json::array();
        for (const GeometryDefinition &geometry : geometries)
        {
            ordered_json item;
            item[key_name] = geometry.get_name();
            item[key_file] = geometry.get_file();
            if (geometry.get_maximum_edge_size().has_value())
            {
                item[key_maximum_edge_size] = *geometry.get_maximum_edge_size();
            }
            list.push_back(std::move(item));
        }
        options.emplace_back(key_geometries, std::move(list));
    }
    if (!fluid_materials.empty() || !solid_materials.empty())
    {
        ordered_json materials;
        for (const MaterialType type : {MaterialType::fluid, MaterialType::solid})
        {
            const auto &list = get_materials(type);
            if (list.empty())
            {
                continue;
            }
            ordered_json written = ordered_json::array();
            for (const MaterialDefinition &material : list)
            {
                written.push_back(write_material(material));
            }
            materials[materials_key_of(type)] = std::move(written);
        }
        options.emplace_back(key_materials, std::move(materials));
    }
    if (!particle_groups.empty())
    {
        ordered_json groups = ordered_json::array();
        for (const ParticleGroupDefinition &group : particle_groups)
        {
            groups.push_back(write_particle_group(group));
        }
        options.emplace_back(key_particle_groups, std::move(groups));
    }
    if (!volumetric_sources.empty())
    {
        ordered_json list = ordered_json::array();
        for (const VolumetricSource &source : volumetric_sources)
        {
            ordered_json item;
            item[key_name] = source.get_name();
            item[key_particle_group] = source.get_particle_group();
            item[key_box_region] = source.get_box_region();
            if (source.get_seed_point_mode() == SeedPointMode::center)
            {
                item[key_seed_point] = seed_point_center;
            }
            else
            {
                item[key_seed_point] = write_real3(source.get_custom_seed_point());
            }
            list.push_back(std::move(item));
        }
        ordered_json sources;
        sources[key_volumetric_sources] = std::move(list);
        options.emplace_back(key_sources, std::move(sources));
    }
    ordered_json global_settings;
    global_settings[key_gravity] = write_real3(gravity);
    global_settings[key_maximum_expected_velocity] = maximum_expected_velocity;
    global_settings[key_kernel_type] = kernel_type_name(kernel_type);
    options.emplace_back(key_global_settings, std::move(global_settings));
    ordered_json solver;
    solver[key_simulation_time] = simulation_time;
    solver[key_output_interval] = output_interval;
    solver[key_run_mode] = std::string(run_mode_name(run_mode));
    options.emplace_back(key_solver, std::move(solver));
    ordered_json particles;
    ordered_json particles_visualization;
    particles_visualization[key_opacity] = particles_opacity;
    particles_visualization[key_color_by] = particles_coloring.quantity.has_value()
                                                ? std::string(name_of(*particles_coloring.quantity))
                                                : std::string(color_by_none);
    particles_visualization[key_color_component] =
        std::string(color_component_name(particles_coloring.component));
    particles[key_visualization_settings] = std::move(particles_visualization);
    options.emplace_back(key_particles, std::move(particles));

    ordered_json j;
    for (const std::string &key : top_level_keys())
    {
        for (auto &option : options)
        {
            if (option.first == key)
            {
                j[key] = std::move(option.second);
            }
        }
    }

    // Write a temporary file next to the target, then move it over the target.
    std::filesystem::path temporary_path = json_path;
    temporary_path += ".tmp";
    {
        std::ofstream file(temporary_path);
        if (!file.is_open())
        {
            throw std::runtime_error("Could not write configuration file: " + json_path.string());
        }
        file << j.dump(4) << '\n';
        if (!file.good())
        {
            file.close();
            std::filesystem::remove(temporary_path);
            throw std::runtime_error("Could not write configuration file: " + json_path.string());
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary_path, json_path, error);
    if (error)
    {
        std::filesystem::remove(temporary_path, error);
        throw std::runtime_error("Could not write configuration file: " + json_path.string());
    }
}

// --- editing -------------------------------------------------------------------

std::optional<std::size_t>
ParticlesPlaygroundConfiguration::find_box_region(const std::string &name) const
{
    const auto found = std::find_if(box_regions.begin(), box_regions.end(),
                                    [&name](const PlaygroundSmartBoxDefinition &box)
                                    { return box.get_name() == name; });
    if (found == box_regions.end())
    {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(box_regions.begin(), found));
}

void ParticlesPlaygroundConfiguration::check_new_box(
    const PlaygroundSmartBoxDefinition &box, std::optional<std::size_t> replaced_index) const
{
    if (box.get_name().empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    if (!box.get_is_defined())
    {
        throw std::runtime_error("the box \"" + box.get_name() +
                                 "\" has no size: give it a center and dimensions, or lower "
                                 "and upper limits");
    }
    const auto existing = find_box_region(box.get_name());
    if (existing.has_value() && existing != replaced_index)
    {
        throw std::runtime_error("the name \"" + box.get_name() +
                                 "\" is already used by box_regions[" +
                                 std::to_string(existing.value()) + "]");
    }
}

void ParticlesPlaygroundConfiguration::add_box_region(PlaygroundSmartBoxDefinition box)
{
    check_new_box(box, std::nullopt);
    box_regions.push_back(std::move(box));
}

void ParticlesPlaygroundConfiguration::insert_box_region(std::size_t position,
                                                         PlaygroundSmartBoxDefinition box)
{
    if (position > box_regions.size())
    {
        throw std::out_of_range("cannot insert a box at position " + std::to_string(position));
    }
    check_new_box(box, std::nullopt);
    box_regions.insert(box_regions.begin() + static_cast<std::ptrdiff_t>(position), std::move(box));
}

void ParticlesPlaygroundConfiguration::replace_box_region(std::size_t index,
                                                          PlaygroundSmartBoxDefinition box)
{
    const std::string old_name = box_regions.at(index).get_name(); // throws for a bad index
    check_new_box(box, index);
    // A custom seed point of a source of this box must stay inside the box
    for (const VolumetricSource &source : volumetric_sources)
    {
        if (source.get_box_region() == old_name &&
            source.get_seed_point_mode() == SeedPointMode::custom &&
            !is_inside(source.get_custom_seed_point(), box))
        {
            throw std::runtime_error("the seed point of the volumetric source \"" +
                                     source.get_name() + "\" would be outside the box \"" +
                                     box.get_name() + "\": move the seed point first");
        }
    }
    // Sources that use this box follow its new name
    for (VolumetricSource &source : volumetric_sources)
    {
        if (source.get_box_region() == old_name)
        {
            source.set_box_region(box.get_name());
        }
    }

    const bool was_domain = has_domain() && old_name == domain_name;
    if (was_domain)
    {
        domain_name = box.get_name();
    }
    box_regions.at(index) = std::move(box);
}

void ParticlesPlaygroundConfiguration::remove_box_region(std::size_t index)
{
    if (index >= box_regions.size())
    {
        throw std::out_of_range("box_regions has no box number " + std::to_string(index));
    }
    for (const VolumetricSource &source : volumetric_sources)
    {
        if (source.get_box_region() == box_regions.at(index).get_name())
        {
            throw std::runtime_error("the box \"" + box_regions.at(index).get_name() +
                                     "\" is used by the volumetric source \"" + source.get_name() +
                                     "\": choose another box for the source, or delete the "
                                     "source first");
        }
    }
    const auto position = box_regions.begin() + static_cast<std::ptrdiff_t>(index);
    if (has_domain() && position->get_name() == domain_name)
    {
        domain_name.clear();
    }
    box_regions.erase(position);
}

PlaygroundSmartBoxDefinition ParticlesPlaygroundConfiguration::get_domain_box() const
{
    const auto index = find_box_region(domain_name); // nothing found when there is no domain
    if (!index.has_value())
    {
        return {};
    }
    return box_regions.at(*index);
}

void ParticlesPlaygroundConfiguration::set_domain_name(std::string name)
{
    if (!name.empty() && !find_box_region(name).has_value())
    {
        throw std::runtime_error("domain: there is no box named \"" + name + "\" in box_regions");
    }
    domain_name = std::move(name);
}

void ParticlesPlaygroundConfiguration::set_particles_opacity(Real opacity)
{
    if (!std::isfinite(opacity) || opacity < 0 || opacity > 1)
    {
        throw std::runtime_error(std::string(opacity_rule()));
    }
    particles_opacity = opacity;
}

void ParticlesPlaygroundConfiguration::set_particles_coloring(const ParticleColoring &coloring)
{
    if (coloring.quantity.has_value() && !can_color_particles(info_of(*coloring.quantity)))
    {
        throw std::runtime_error(color_by_rule());
    }
    particles_coloring = normalized(coloring);
}

void ParticlesPlaygroundConfiguration::set_domain_ruler_divisions(int divisions)
{
    if (divisions < 1 || divisions > max_ruler_divisions)
    {
        throw std::runtime_error(ruler_divisions_rule());
    }
    domain_ruler_divisions = divisions;
}

Real3 ParticlesPlaygroundConfiguration::default_gravity()
{
    Real3 g;
    g.x = 0;
    g.y = static_cast<Real>(-9.81);
    g.z = 0;
    return g;
}

void ParticlesPlaygroundConfiguration::set_gravity(const Real3 &value)
{
    if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z))
    {
        throw std::runtime_error(R"(gravity: "x", "y" and "z" must be finite numbers)");
    }
    gravity = value;
}

void ParticlesPlaygroundConfiguration::set_maximum_expected_velocity(Real velocity)
{
    if (!std::isfinite(velocity) || velocity <= 0)
    {
        throw std::runtime_error(
            "global_settings: \"maximum_expected_velocity\" must be greater than 0 (m/s)");
    }
    maximum_expected_velocity = velocity;
}

void ParticlesPlaygroundConfiguration::set_simulation_time(Real time)
{
    if (!std::isfinite(time) || time <= 0)
    {
        throw std::runtime_error("solver: \"simulation_time\" must be greater than 0 (s)");
    }
    simulation_time = time;
}

void ParticlesPlaygroundConfiguration::set_output_interval(Real interval)
{
    if (!std::isfinite(interval) || interval <= 0)
    {
        throw std::runtime_error("solver: \"output_interval\" must be greater than 0 (s)");
    }
    output_interval = interval;
}

const std::vector<MaterialDefinition> &
ParticlesPlaygroundConfiguration::get_materials(MaterialType type) const
{
    return type == MaterialType::fluid ? fluid_materials : solid_materials;
}

std::vector<MaterialDefinition> &ParticlesPlaygroundConfiguration::materials_of(MaterialType type)
{
    return type == MaterialType::fluid ? fluid_materials : solid_materials;
}

std::optional<std::pair<MaterialType, std::size_t>>
ParticlesPlaygroundConfiguration::find_material(const std::string &name) const
{
    for (const MaterialType type : {MaterialType::fluid, MaterialType::solid})
    {
        const auto &list = get_materials(type);
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            if (list.at(i).get_name() == name)
            {
                return std::make_pair(type, i);
            }
        }
    }
    return std::nullopt;
}

void ParticlesPlaygroundConfiguration::check_new_material(
    const MaterialDefinition &material,
    std::optional<std::pair<MaterialType, std::size_t>> replaced) const
{
    if (material.get_name().empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    const auto existing = find_material(material.get_name());
    if (existing.has_value() && existing != replaced)
    {
        throw std::runtime_error("the name \"" + material.get_name() + "\" is already used by " +
                                 materials_key_of(existing->first) + "[" +
                                 std::to_string(existing->second) + "]");
    }
}

void ParticlesPlaygroundConfiguration::add_material(MaterialDefinition material)
{
    check_new_material(material, std::nullopt);
    materials_of(material.get_type()).push_back(std::move(material));
}

void ParticlesPlaygroundConfiguration::replace_material(MaterialType type, std::size_t index,
                                                        MaterialDefinition material)
{
    auto &list = materials_of(type);
    if (index >= list.size())
    {
        throw std::out_of_range(std::string(materials_key_of(type)) + " has no material number " +
                                std::to_string(index));
    }
    if (material.get_type() != type)
    {
        throw std::logic_error("replace_material: the material is of the other type");
    }
    check_new_material(material, std::make_pair(type, index));
    // The particle groups of this material follow its new name
    const std::string old_name = list.at(index).get_name();
    for (ParticleGroupDefinition &group : particle_groups)
    {
        if (group.get_material() == old_name)
        {
            group.set_material(material.get_name());
        }
    }
    list.at(index) = std::move(material);
}

void ParticlesPlaygroundConfiguration::remove_material(MaterialType type, std::size_t index)
{
    auto &list = materials_of(type);
    if (index >= list.size())
    {
        throw std::out_of_range(std::string(materials_key_of(type)) + " has no material number " +
                                std::to_string(index));
    }
    for (const ParticleGroupDefinition &group : particle_groups)
    {
        if (group.get_material() == list.at(index).get_name())
        {
            throw std::runtime_error("the material \"" + list.at(index).get_name() +
                                     "\" is used by the particle group \"" + group.get_name() +
                                     "\": choose another material for the group, or delete the "
                                     "group first");
        }
    }
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(index));
}

std::optional<std::size_t>
ParticlesPlaygroundConfiguration::find_geometry(const std::string &name) const
{
    const auto found = std::find_if(geometries.begin(), geometries.end(),
                                    [&name](const GeometryDefinition &geometry)
                                    { return geometry.get_name() == name; });
    if (found == geometries.end())
    {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(geometries.begin(), found));
}

void ParticlesPlaygroundConfiguration::check_new_geometry(
    const GeometryDefinition &geometry, std::optional<std::size_t> replaced_index) const
{
    if (geometry.get_name().empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    const auto existing = find_geometry(geometry.get_name());
    if (existing.has_value() && existing != replaced_index)
    {
        throw std::runtime_error("the name \"" + geometry.get_name() +
                                 "\" is already used by geometries[" + std::to_string(*existing) +
                                 "]");
    }
    if (geometry.get_file().empty())
    {
        throw std::runtime_error("\"file\" must not be empty (the path of an STL file)");
    }
}

void ParticlesPlaygroundConfiguration::add_geometry(GeometryDefinition geometry)
{
    check_new_geometry(geometry, std::nullopt);
    geometries.push_back(std::move(geometry));
}

void ParticlesPlaygroundConfiguration::replace_geometry(std::size_t index,
                                                        GeometryDefinition geometry)
{
    if (index >= geometries.size())
    {
        throw std::out_of_range("geometries has no geometry number " + std::to_string(index));
    }
    check_new_geometry(geometry, index);
    geometries.at(index) = std::move(geometry);
}

void ParticlesPlaygroundConfiguration::remove_geometry(std::size_t index)
{
    if (index >= geometries.size())
    {
        throw std::out_of_range("geometries has no geometry number " + std::to_string(index));
    }
    geometries.erase(geometries.begin() + static_cast<std::ptrdiff_t>(index));
}

std::optional<std::size_t>
ParticlesPlaygroundConfiguration::find_particle_group(const std::string &name) const
{
    const auto found = std::find_if(particle_groups.begin(), particle_groups.end(),
                                    [&name](const ParticleGroupDefinition &group)
                                    { return group.get_name() == name; });
    if (found == particle_groups.end())
    {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(particle_groups.begin(), found));
}

void ParticlesPlaygroundConfiguration::check_new_group(
    const ParticleGroupDefinition &group, std::optional<std::size_t> replaced_index) const
{
    if (group.get_name().empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    const auto existing = find_particle_group(group.get_name());
    if (existing.has_value() && existing != replaced_index)
    {
        throw std::runtime_error("the name \"" + group.get_name() +
                                 "\" is already used by particle_groups[" +
                                 std::to_string(existing.value()) + "]");
    }
    if (!find_material(group.get_material()).has_value())
    {
        throw std::runtime_error(R"("material": there is no material named ")" +
                                 group.get_material() + "\" in materials");
    }
}

void ParticlesPlaygroundConfiguration::add_particle_group(ParticleGroupDefinition group)
{
    check_new_group(group, std::nullopt);
    particle_groups.push_back(std::move(group));
}

void ParticlesPlaygroundConfiguration::replace_particle_group(std::size_t index,
                                                              ParticleGroupDefinition group)
{
    if (index >= particle_groups.size())
    {
        throw std::out_of_range("particle_groups has no group number " + std::to_string(index));
    }
    check_new_group(group, index);
    // The volumetric sources of this group follow its new name
    const std::string old_name = particle_groups.at(index).get_name();
    for (VolumetricSource &source : volumetric_sources)
    {
        if (source.get_particle_group() == old_name)
        {
            source.set_particle_group(group.get_name());
        }
    }
    particle_groups.at(index) = std::move(group);
}

void ParticlesPlaygroundConfiguration::remove_particle_group(std::size_t index)
{
    if (index >= particle_groups.size())
    {
        throw std::out_of_range("particle_groups has no group number " + std::to_string(index));
    }
    for (const VolumetricSource &source : volumetric_sources)
    {
        if (source.get_particle_group() == particle_groups.at(index).get_name())
        {
            throw std::runtime_error("the particle group \"" +
                                     particle_groups.at(index).get_name() +
                                     "\" is used by the volumetric source \"" + source.get_name() +
                                     "\": choose another particle group for the source, or delete "
                                     "the source first");
        }
    }
    particle_groups.erase(particle_groups.begin() + static_cast<std::ptrdiff_t>(index));
}

std::optional<std::size_t>
ParticlesPlaygroundConfiguration::find_volumetric_source(const std::string &name) const
{
    const auto found =
        std::find_if(volumetric_sources.begin(), volumetric_sources.end(),
                     [&name](const VolumetricSource &source) { return source.get_name() == name; });
    if (found == volumetric_sources.end())
    {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(volumetric_sources.begin(), found));
}

void ParticlesPlaygroundConfiguration::check_new_source(
    const VolumetricSource &source, std::optional<std::size_t> replaced_index) const
{
    if (source.get_name().empty())
    {
        throw std::runtime_error("\"name\" must not be empty");
    }
    const auto existing = find_volumetric_source(source.get_name());
    if (existing.has_value() && existing != replaced_index)
    {
        throw std::runtime_error("the name \"" + source.get_name() +
                                 "\" is already used by volumetric_sources[" +
                                 std::to_string(existing.value()) + "]");
    }
    if (!find_particle_group(source.get_particle_group()).has_value())
    {
        throw std::runtime_error(R"("particle_group": there is no particle group named ")" +
                                 source.get_particle_group() + "\" in particle_groups");
    }
    const auto box_index = find_box_region(source.get_box_region());
    if (!box_index.has_value())
    {
        throw std::runtime_error(R"("box_region": there is no box named ")" +
                                 source.get_box_region() + "\" in box_regions");
    }
    const PlaygroundSmartBoxDefinition &box = box_regions.at(*box_index);
    if (source.get_seed_point_mode() == SeedPointMode::custom &&
        !is_inside(source.get_custom_seed_point(), box))
    {
        throw std::runtime_error("\"seed_point\" " +
                                 describe_real3(source.get_custom_seed_point()) +
                                 " is outside its box region \"" + box.get_name() + "\" " +
                                 describe_real3(box.get_box_lower_bounds()) + " to " +
                                 describe_real3(box.get_box_upper_bounds()));
    }
}

void ParticlesPlaygroundConfiguration::add_volumetric_source(VolumetricSource source)
{
    check_new_source(source, std::nullopt);
    volumetric_sources.push_back(std::move(source));
}

void ParticlesPlaygroundConfiguration::replace_volumetric_source(std::size_t index,
                                                                 VolumetricSource source)
{
    if (index >= volumetric_sources.size())
    {
        throw std::out_of_range("volumetric_sources has no source number " + std::to_string(index));
    }
    check_new_source(source, index);
    volumetric_sources.at(index) = std::move(source);
}

void ParticlesPlaygroundConfiguration::remove_volumetric_source(std::size_t index)
{
    if (index >= volumetric_sources.size())
    {
        throw std::out_of_range("volumetric_sources has no source number " + std::to_string(index));
    }
    volumetric_sources.erase(volumetric_sources.begin() + static_cast<std::ptrdiff_t>(index));
}

Real3 ParticlesPlaygroundConfiguration::get_seed_point(std::size_t index) const
{
    const VolumetricSource &source = volumetric_sources.at(index);
    if (source.get_seed_point_mode() == SeedPointMode::custom)
    {
        return source.get_custom_seed_point();
    }
    const auto box_index = find_box_region(source.get_box_region());
    if (!box_index.has_value())
    {
        // cannot happen: the rules keep the box of every source in box_regions
        throw std::logic_error("the box of the volumetric source \"" + source.get_name() +
                               "\" is missing");
    }
    return box_regions.at(*box_index).get_box_center();
}

std::vector<std::string> ParticlesPlaygroundConfiguration::top_level_keys()
{
    return {
        key_project_name,    key_global_settings, key_box_regions, key_geometries, key_materials,
        key_particle_groups, key_sources,         key_domain,      key_solver,     key_particles,
    };
}

std::vector<std::string> ParticlesPlaygroundConfiguration::option_keys()
{
    return {
        key_project_name,
        key_box_regions,
        key_name,
        key_center,
        key_dimensions,
        key_lower_limit,
        key_upper_limit,
        key_domain,
        key_box_region,
        key_geometries,
        key_file,
        key_maximum_edge_size,
        key_visualization_settings,
        key_ruler_divisions,
        key_sources,
        key_volumetric_sources,
        key_seed_point,
        key_materials,
        key_fluid_materials,
        key_solid_materials,
        key_density,
        key_viscosity,
        key_particle_groups,
        key_size,
        key_kernel_factor,
        key_material,
        key_particle_group,
        key_global_settings,
        key_gravity,
        key_maximum_expected_velocity,
        key_kernel_type,
        key_solver,
        key_simulation_time,
        key_output_interval,
        key_run_mode,
        key_particles,
        key_opacity,
        key_color_by,
        key_color_component,
    };
}
