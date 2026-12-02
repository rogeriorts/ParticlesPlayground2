#pragma once

#include <configuration/particles_playground_configuration.h>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

// One of the two vectors that describe a box, as shown in the window
enum class BoxVector : std::uint8_t
{
    center,
    dimensions,
    lower_limit,
    upper_limit,
};

// One property of a material, as shown in the window
enum class MaterialProperty : std::uint8_t
{
    density,
    viscosity,      // fluid
    youngs_modulus, // solid
    conductivity,
    specific_heat,
    thermal_expansion_coefficient,
    reference_temperature,
};

// One number of a particle group, as shown in the window
enum class ParticleGroupProperty : std::uint8_t
{
    size,
    kernel_factor,
};

// What the user interface edits: a configuration plus the file it belongs to and whether it has
// unsaved changes. No Qt in here, so all of this is tested without opening a window.
//
// Every edit either succeeds (and marks the document as modified) or throws and changes
// nothing; the window shows the error message and reloads its fields from the document.
// The edits of several items at once (the items selected together in the project tree) are
// all or nothing too: they are done on a copy of the configuration, which replaces it only when
// every item was changed without breaking a rule.
class ConfigurationDocument
{
  public:
    static constexpr const char *untitled_project_name = "untitled";

    // A new, empty document: no file, not modified.
    ConfigurationDocument();

    // --- files ------------------------------------------------------------------
    void new_document();
    // Throws what ParticlesPlaygroundConfiguration::read_file throws; on error nothing changes.
    // If the file lacked visualization settings that must be there, they are added with
    // default values (get_added_defaults() lists them) and the document is modified, so that
    // saving writes them into the file.
    void open(const std::filesystem::path &json_path);
    // Same, and fills `report` with what was read, step by step (also when it fails).
    void open(const std::filesystem::path &json_path, ConfigurationReadReport &report);
    // What the last open() added with default values (empty if nothing was missing).
    [[nodiscard]] const std::vector<std::string> &get_added_defaults() const
    {
        return added_defaults;
    }
    // Saves to the current file. Throws std::logic_error if the document has no file yet (use
    // save_as), and std::runtime_error if writing fails (the document stays modified).
    void save();
    void save_as(const std::filesystem::path &json_path);

    [[nodiscard]] bool has_file() const
    {
        return !file_path.empty();
    }
    [[nodiscard]] const std::filesystem::path &get_file_path() const
    {
        return file_path;
    }
    [[nodiscard]] bool is_modified() const
    {
        return modified;
    }
    // File name for the window title, e.g. "dam_break_3d.json" or "untitled".
    [[nodiscard]] std::string display_name() const;

    [[nodiscard]] const ParticlesPlaygroundConfiguration &get_configuration() const
    {
        return configuration;
    }

    // --- edits ------------------------------------------------------------------
    void set_project_name(std::string name);
    // Adds a 1 x 1 x 1 box at the origin with a free name ("box", "box 2", "box 3", ...) and
    // returns its index.
    std::size_t add_box();
    // Adds a copy of a box with a free name ("<name> copy", "<name> copy 2", ...) right after
    // it, and returns the index of the copy.
    std::size_t duplicate_box(std::size_t index);
    void remove_box(std::size_t index);
    void replace_box(std::size_t index, PlaygroundSmartBoxDefinition box);
    // An empty name removes the domain.
    void set_domain_name(std::string name);
    void set_domain_ruler_divisions(int divisions);

    // Adds a volumetric source with a free name ("source", "source 2", ...), in the first box
    // region that is not the domain (or the domain if it is the only box), with the first
    // particle group and its seed point at the center; returns its index. Throws
    // std::runtime_error if there are no box regions or no particle groups.
    std::size_t add_volumetric_source();
    // Does nothing if the source is the same as the current one.
    void replace_volumetric_source(std::size_t index, VolumetricSource source);
    void remove_volumetric_source(std::size_t index);

    // --- several items at once ------------------------------------------------------
    // Each of these changes one setting in every listed item and leaves their other settings as
    // they are. Nothing changes if the setting already has that value in every item, or if one
    // item would break a rule (std::runtime_error, with the reason).

    // Sets one coordinate (axis 0, 1, 2 for x, y, z) of one vector of each box. Each box keeps
    // the way it is defined (center and dimensions, or lower and upper limits).
    void set_box_vector_component(const std::vector<std::size_t> &boxes, BoxVector vector, int axis,
                                  Real value);
    // Same, but moves the coordinate of each box by `delta` from its own value (an arrow click
    // on a field that shows "(several)").
    void shift_box_vector_component(const std::vector<std::size_t> &boxes, BoxVector vector,
                                    int axis, Real delta);
    // Each box is described the other way; it does not move.
    void set_box_definition_mode(const std::vector<std::size_t> &boxes, BoxDefinitionMode mode);
    void set_sources_particle_group(const std::vector<std::size_t> &sources,
                                    const std::string &group_name);
    void set_sources_box_region(const std::vector<std::size_t> &sources,
                                const std::string &box_name);
    // To custom: each source starts from the seed point it has (the center of its box).
    void set_sources_seed_point_mode(const std::vector<std::size_t> &sources, SeedPointMode mode);
    // Sets one coordinate of the seed point of each source; a source at the center becomes
    // custom, starting from the center.
    void set_sources_seed_point_component(const std::vector<std::size_t> &sources, int axis,
                                          Real value);
    // Same, but moves the coordinate of each seed point by `delta` from its own value.
    void shift_sources_seed_point_component(const std::vector<std::size_t> &sources, int axis,
                                            Real delta);
    // Removes these volumetric sources and particle groups, then these boxes and materials (so a
    // box or a material used only by items removed with it can go too).
    void remove_items(const std::vector<std::size_t> &boxes,
                      const std::vector<std::size_t> &sources,
                      const std::vector<std::size_t> &fluid_materials = {},
                      const std::vector<std::size_t> &solid_materials = {},
                      const std::vector<std::size_t> &particle_groups = {});

    // --- particle groups -------------------------------------------------------------
    // Adds a group with a free name ("particle group", "particle group 2", ...), size 0.01 m,
    // kernel factor 1.3 and the first material (fluids first); returns its index. Throws
    // std::runtime_error if there is no material.
    std::size_t add_particle_group();
    // Does nothing if the group is the same as the current one.
    void replace_particle_group(std::size_t index, ParticleGroupDefinition group);
    // Sets the size or the kernel factor of each listed group (all or nothing).
    void set_particle_groups_property(const std::vector<std::size_t> &groups,
                                      ParticleGroupProperty property, Real value);
    void set_particle_groups_material(const std::vector<std::size_t> &groups,
                                      const std::string &material_name);
    [[nodiscard]] std::string free_particle_group_name(const std::string &base) const;

    // --- materials -------------------------------------------------------------------
    // Adds a material with a free name ("fluid", "fluid 2", ... or "solid", ...) and default
    // values (fluid: water, 1000 kg/m3 and 0.001 Pa s; solid: 2500 kg/m3 and 1e9 Pa), without
    // thermal properties; returns its index in the list of its kind.
    std::size_t add_material(MaterialKind kind);
    // Does nothing if the material is the same as the current one.
    void replace_material(MaterialKind kind, std::size_t index, MaterialDefinition material);
    // Sets one property in each listed material of this kind (all or nothing). A thermal property
    // needs the thermal properties of each material to be on.
    void set_materials_property(MaterialKind kind, const std::vector<std::size_t> &materials,
                                MaterialProperty property, Real value);
    // Turns the thermal properties of each material on (with default values: water for a fluid,
    // steel for a solid, at 293.15 K) or off. A material that has them already keeps its values.
    void set_materials_thermal(MaterialKind kind, const std::vector<std::size_t> &materials,
                               bool on);
    // The default thermal properties of a kind (used when they are turned on).
    [[nodiscard]] static ThermalProperties default_thermal_properties(MaterialKind kind);
    // Same as free_box_name, for the names of the materials (fluid and solid).
    [[nodiscard]] std::string free_material_name(const std::string &base) const;

    // First name of the form "<base>", "<base> 2", "<base> 3", ... that no box uses.
    [[nodiscard]] std::string free_box_name(const std::string &base) const;
    // Same, for the names of the volumetric sources.
    [[nodiscard]] std::string free_source_name(const std::string &base) const;

  private:
    // Runs `change` on a copy of the configuration, then keeps the copy (and marks the
    // document as modified) if something changed. If `change` throws, nothing changes.
    template <typename Change> void edit_copy(Change change);
    // The coordinate of each item becomes new_value(its old coordinate).
    void change_box_vector_component(const std::vector<std::size_t> &boxes, BoxVector vector,
                                     int axis, const std::function<Real(Real)> &new_value);
    void change_sources_seed_point_component(const std::vector<std::size_t> &sources, int axis,
                                             const std::function<Real(Real)> &new_value);

    ParticlesPlaygroundConfiguration configuration;
    std::filesystem::path file_path;
    bool modified{false};
    std::vector<std::string> added_defaults;
};
