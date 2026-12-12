#pragma once

#include <configuration/configuration_read_report.h>
#include <cstddef>
#include <data/kernel_type.h>
#include <data/material_definition.h>
#include <data/particle_coloring.h>
#include <data/geometry_definition.h>
#include <data/particle_group_definition.h>
#include <data/playground_smart_box_definition.h>
#include <data/run_mode.h>
#include <data/volumetric_source.h>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// In-memory model of the configuration file (the json file written by the user).
//
// It is read from and written to disk here, and only here, so reading and writing always agree.
// It can also be edited (this is what the user interface does) through methods that keep it
// valid at all times:
//   - every box has a non empty name and a defined geometry,
//   - box names are unique,
//   - every geometry has a non empty, unique name and a file (whether the file can be read is
//     checked by who reads it, not here),
//   - the domain, if any, is the name of an existing box,
//   - the ruler of the domain has from 1 to max_ruler_divisions divisions,
//   - every volumetric source has a non empty, unique name, the name of an existing particle
//     group and of an existing box region, and a custom seed point inside that box region,
//   - every material has a non empty name, unique among all the materials (fluid and solid),
//     and properties in their ranges (checked by MaterialDefinition),
//   - every particle group has a non empty, unique name, a size and a kernel factor in their
//     ranges (checked by ParticleGroupDefinition) and the name of an existing material,
//   - the global settings: the gravity is a vector of finite numbers, the maximum expected
//     velocity a finite number greater than 0,
//   - the solver settings: the simulation time and the output interval are finite numbers
//     greater than 0, the run mode is gpu or cpu,
//   - the opacity of the particles is a number from 0 to 1, and they are colored by a quantity
//     saved on disk, or by none.
// Methods that would break one of these rules throw std::runtime_error and change nothing.
class ParticlesPlaygroundConfiguration
{
  public:
    // Reads a configuration file. Throws std::runtime_error if the file cannot be opened or a
    // rule above is broken (the message says where, e.g. "box_regions[1]: ..."), and
    // nlohmann::json exceptions if it is malformed or a required key is missing.
    //
    // Before reading, a validation step makes sure the options that must have visualization
    // settings (options_with_visualization_settings()) have all of them: each one the file
    // leaves out is added with its default value.
    [[nodiscard]] static ParticlesPlaygroundConfiguration
    read_file(const std::filesystem::path &json_path);
    // Same, and tells what the validation step added, one line per setting, e.g.
    // "domain > visualization_settings > ruler_divisions = 10" (empty if nothing was missing).
    // `added_defaults` is only changed when the file is read without error.
    [[nodiscard]] static ParticlesPlaygroundConfiguration
    read_file(const std::filesystem::path &json_path, std::vector<std::string> &added_defaults);
    // Same, and writes in `report`, step by step, what was read: every key of every item with
    // its status (found, absent, added with its default value, or the error that stopped the
    // reading). The report is filled also when reading fails, up to the error; the session log
    // of the window prints it with format_read_report().
    [[nodiscard]] static ParticlesPlaygroundConfiguration
    read_file(const std::filesystem::path &json_path, ConfigurationReadReport &report);

    // The options (top-level keys, i.e. items of the project tree) that MUST have visualization
    // settings: when one of them is in a configuration file, its "visualization_settings" is
    // completed with default values. Currently: "domain".
    [[nodiscard]] static std::vector<std::string> options_with_visualization_settings();

    // Writes the configuration file (the top-level keys in the order of top_level_keys(); each
    // box in the form it was defined in). The file is first written next to the target and then
    // moved over it, so an existing file is never left half written. Throws std::runtime_error on
    // failure.
    void write_file(const std::filesystem::path &json_path) const;

    // --- project name ------------------------------------------------------
    [[nodiscard]] const std::string &get_project_name() const
    {
        return project_name;
    }
    void set_project_name(std::string name)
    {
        project_name = std::move(name);
    }

    // --- box regions -------------------------------------------------------
    [[nodiscard]] const std::vector<PlaygroundSmartBoxDefinition> &get_box_regions() const
    {
        return box_regions;
    }
    // Index of the box with this name, if there is one.
    [[nodiscard]] std::optional<std::size_t> find_box_region(const std::string &name) const;

    // Adds a box at the end of the list.
    void add_box_region(PlaygroundSmartBoxDefinition box);
    // Inserts a box so that it becomes box number `position` (0 to size). Throws
    // std::out_of_range for a bad position.
    void insert_box_region(std::size_t position, PlaygroundSmartBoxDefinition box);
    // Replaces the box at `index`. If the name changes, the domain and the volumetric sources
    // that use the box follow the new name. Refused if a custom seed point of a source of this
    // box would end up outside it. Throws std::out_of_range for a bad index.
    void replace_box_region(std::size_t index, PlaygroundSmartBoxDefinition box);
    // Removes the box at `index`. If it was the domain, the configuration has no domain anymore.
    // Refused (std::runtime_error) while a volumetric source uses it. Throws std::out_of_range
    // for a bad index.
    void remove_box_region(std::size_t index);

    // --- domain --------------------------------------------------------------
    [[nodiscard]] bool has_domain() const
    {
        return !domain_name.empty();
    }
    // Name of the domain box ("" when there is no domain).
    [[nodiscard]] const std::string &get_domain_name() const
    {
        return domain_name;
    }
    // Copy of the domain box; not defined (get_is_defined() == false) when there is no domain.
    [[nodiscard]] PlaygroundSmartBoxDefinition get_domain_box() const;
    // Makes the box with this name the domain. An empty name removes the domain.
    void set_domain_name(std::string name);

    // Number of divisions of the ruler drawn on the edges of the domain box (from 1 to
    // max_ruler_divisions). Kept when the domain is removed; written only with a domain.
    static constexpr int default_ruler_divisions = 10;
    static constexpr int max_ruler_divisions = 100;
    [[nodiscard]] int get_domain_ruler_divisions() const
    {
        return domain_ruler_divisions;
    }
    // Throws std::runtime_error if `divisions` is not from 1 to max_ruler_divisions.
    void set_domain_ruler_divisions(int divisions);

    // --- global settings ---------------------------------------------------------------
    // The settings of the whole simulation ("global_settings" in the file, Global Settings in the
    // project tree). Each one is optional in the file (it then has its default value), and all
    // of them are always written.

    // The acceleration of gravity, in m/s2.
    [[nodiscard]] static Real3 default_gravity();
    [[nodiscard]] const Real3 &get_gravity() const
    {
        return gravity;
    }
    // Throws std::runtime_error if a component is not a finite number.
    void set_gravity(const Real3 &value);

    // The highest velocity the particles are expected to reach, in m/s.
    static constexpr Real default_maximum_expected_velocity = 1.0;
    [[nodiscard]] Real get_maximum_expected_velocity() const
    {
        return maximum_expected_velocity;
    }
    // Throws std::runtime_error if `velocity` is not a finite number greater than 0.
    void set_maximum_expected_velocity(Real velocity);

    // The SPH kernel.
    static constexpr KernelType default_kernel_type = KernelType::wendland;
    [[nodiscard]] KernelType get_kernel_type() const
    {
        return kernel_type;
    }
    void set_kernel_type(KernelType type)
    {
        kernel_type = type;
    }

    // --- solver settings ---------------------------------------------------------------
    // How the simulation is run ("solver" in the file, Solver in the project tree). Each one is
    // optional in the file (it then has its default value), and all are always written.

    // How long the simulation runs, in s (simulated time).
    static constexpr Real default_simulation_time = 1.0;
    [[nodiscard]] Real get_simulation_time() const
    {
        return simulation_time;
    }
    // Throws std::runtime_error if `time` is not a finite number greater than 0.
    void set_simulation_time(Real time);

    // The simulated time between two outputs of the results, in s.
    static constexpr Real default_output_interval = 0.01;
    [[nodiscard]] Real get_output_interval() const
    {
        return output_interval;
    }
    // Throws std::runtime_error if `interval` is not a finite number greater than 0.
    void set_output_interval(Real interval);

    // Where the simulation runs: on the GPU (CUDA) or on the CPU.
    static constexpr RunMode default_run_mode = RunMode::gpu;
    [[nodiscard]] RunMode get_run_mode() const
    {
        return run_mode;
    }
    void set_run_mode(RunMode mode)
    {
        run_mode = mode;
    }

    // --- particles (visualization settings only) --------------------------------------
    // How the particles are drawn in the 3D view ("particles" > "visualization_settings" in the
    // file, Particles in the project tree). Always written.

    // From 0 (invisible) to 1 (opaque).
    static constexpr Real default_particles_opacity = 1.0;
    [[nodiscard]] Real get_particles_opacity() const
    {
        return particles_opacity;
    }
    // Throws std::runtime_error if `opacity` is not a number from 0 to 1.
    void set_particles_opacity(Real opacity);

    // What colors the particles: "color_by" (a quantity saved on disk, or "none" for one solid
    // color) and "color_component" ("magnitude", "x", "y", "z"; used only by a vector quantity).
    // Default: solid color.
    [[nodiscard]] const ParticleColoring &get_particles_coloring() const
    {
        return particles_coloring;
    }
    // Keeps it normalized (a scalar quantity, or none, gets magnitude). Throws
    // std::runtime_error if the quantity is not saved on disk.
    void set_particles_coloring(const ParticleColoring &coloring);

    // --- geometries (triangles of STL files) -----------------------------------------
    [[nodiscard]] const std::vector<GeometryDefinition> &get_geometries() const
    {
        return geometries;
    }
    // Index of the geometry with this name, if there is one.
    [[nodiscard]] std::optional<std::size_t> find_geometry(const std::string &name) const;
    // Adds a geometry at the end of the list.
    void add_geometry(GeometryDefinition geometry);
    // Replaces the geometry at `index`. Throws std::out_of_range for a bad index.
    void replace_geometry(std::size_t index, GeometryDefinition geometry);
    // Removes the geometry at `index`. Throws std::out_of_range for a bad index.
    void remove_geometry(std::size_t index);

    // --- materials -------------------------------------------------------------------
    // The fluid materials or the solid materials, in the order of the file.
    [[nodiscard]] const std::vector<MaterialDefinition> &get_materials(MaterialType type) const;
    // The type and the index of the material with this name, if there is one.
    [[nodiscard]] std::optional<std::pair<MaterialType, std::size_t>>
    find_material(const std::string &name) const;
    // Adds a material at the end of the list of its type.
    void add_material(MaterialDefinition material);
    // Replaces the material at `index` in the list of `type`; the new one must be of that type
    // (std::logic_error otherwise). If the name changes, the particle groups of the material
    // follow the new name. Throws std::out_of_range for a bad index.
    void replace_material(MaterialType type, std::size_t index, MaterialDefinition material);
    // Refused (std::runtime_error) while a particle group uses the material. Throws
    // std::out_of_range for a bad index.
    void remove_material(MaterialType type, std::size_t index);

    // --- particle groups -------------------------------------------------------------
    [[nodiscard]] const std::vector<ParticleGroupDefinition> &get_particle_groups() const
    {
        return particle_groups;
    }
    // Index of the particle group with this name, if there is one.
    [[nodiscard]] std::optional<std::size_t> find_particle_group(const std::string &name) const;
    // Adds a group at the end of the list.
    void add_particle_group(ParticleGroupDefinition group);
    // If the name changes, the volumetric sources of the group follow the new name. Throws
    // std::out_of_range for a bad index.
    void replace_particle_group(std::size_t index, ParticleGroupDefinition group);
    // Refused (std::runtime_error) while a volumetric source uses the group. Throws
    // std::out_of_range for a bad index.
    void remove_particle_group(std::size_t index);

    // --- sources (volumetric sources) ------------------------------------------------
    [[nodiscard]] const std::vector<VolumetricSource> &get_volumetric_sources() const
    {
        return volumetric_sources;
    }
    // Index of the volumetric source with this name, if there is one.
    [[nodiscard]] std::optional<std::size_t> find_volumetric_source(const std::string &name) const;
    // Adds a source at the end of the list.
    void add_volumetric_source(VolumetricSource source);
    // Replaces the source at `index`. Throws std::out_of_range for a bad index.
    void replace_volumetric_source(std::size_t index, VolumetricSource source);
    // Removes the source at `index`. Throws std::out_of_range for a bad index.
    void remove_volumetric_source(std::size_t index);
    // The seed point of the source at `index`: the center of its box region, or its custom point.
    [[nodiscard]] Real3 get_seed_point(std::size_t index) const;

    // The top-level keys of the configuration file in their fixed order: project_name,
    // global_settings, box_regions, geometries, materials, particle_groups, sources, domain,
    // solver, particles. It is the order of the items of the project tree (Project, Global
    // Settings, Regions, Geometries, Materials, Particle Groups, Sources, Domain, Solver,
    // Particles), which are built from this list, and the order in which write_file writes them. A
    // file written by hand may have them in any order.
    [[nodiscard]] static std::vector<std::string> top_level_keys();

    // Every json key of the configuration file. A test checks that each one is documented in
    // docs/user_manual.md, so add new keys here too.
    [[nodiscard]] static std::vector<std::string> option_keys();

  private:
    // Checks a box before it enters the list. `replaced_index` is the box it replaces, if any,
    // so that a box may keep its own name.
    void check_new_box(const PlaygroundSmartBoxDefinition &box,
                       std::optional<std::size_t> replaced_index) const;
    // Checks a geometry before it enters the list, like check_new_box.
    void check_new_geometry(const GeometryDefinition &geometry,
                            std::optional<std::size_t> replaced_index) const;
    // Checks a material before it enters a list. `replaced` is the material it replaces.
    void check_new_material(const MaterialDefinition &material,
                            std::optional<std::pair<MaterialType, std::size_t>> replaced) const;
    [[nodiscard]] std::vector<MaterialDefinition> &materials_of(MaterialType type);
    // Checks a particle group before it enters the list, like check_new_box.
    void check_new_group(const ParticleGroupDefinition &group,
                         std::optional<std::size_t> replaced_index) const;
    // Checks a source before it enters the list, like check_new_box.
    void check_new_source(const VolumetricSource &source,
                          std::optional<std::size_t> replaced_index) const;

    std::string project_name;
    std::vector<PlaygroundSmartBoxDefinition> box_regions;
    std::string domain_name;
    std::vector<GeometryDefinition> geometries;
    int domain_ruler_divisions{default_ruler_divisions};
    std::vector<VolumetricSource> volumetric_sources;
    std::vector<MaterialDefinition> fluid_materials;
    std::vector<MaterialDefinition> solid_materials;
    std::vector<ParticleGroupDefinition> particle_groups;
    Real3 gravity{default_gravity()};
    Real maximum_expected_velocity{default_maximum_expected_velocity};
    KernelType kernel_type{default_kernel_type};
    Real simulation_time{default_simulation_time};
    Real output_interval{default_output_interval};
    RunMode run_mode{default_run_mode};
    Real particles_opacity{default_particles_opacity};
    ParticleColoring particles_coloring;
};
