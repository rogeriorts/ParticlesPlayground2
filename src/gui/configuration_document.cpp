#include <gui/configuration_document.h>

#include <solver/geometry_import.h>
#include <solver/stl_file.h>

#include <algorithm>
#include <functional>
#include <stdexcept>

#include <utility>

ConfigurationDocument::ConfigurationDocument()
{
    new_document();
}

void ConfigurationDocument::new_document()
{
    ParticlesPlaygroundConfiguration empty;
    empty.set_project_name(untitled_project_name);
    configuration = std::move(empty);
    file_path.clear();
    modified = false;
    added_defaults.clear();
}

void ConfigurationDocument::open(const std::filesystem::path &json_path)
{
    ConfigurationReadReport report;
    open(json_path, report);
}

void ConfigurationDocument::open(const std::filesystem::path &json_path,
                                 ConfigurationReadReport &report)
{
    auto opened = ParticlesPlaygroundConfiguration::read_file(json_path, report); // throws first
    configuration = std::move(opened);
    file_path = json_path;
    // Settings added with default values are not in the file yet: saving writes them
    modified = !report.added_defaults.empty();
    added_defaults = report.added_defaults;
}

void ConfigurationDocument::save()
{
    if (!has_file())
    {
        throw std::logic_error("the document has no file yet: use save_as");
    }
    configuration.write_file(file_path);
    modified = false;
}

void ConfigurationDocument::save_as(const std::filesystem::path &json_path)
{
    // The STL paths, written for the new folder
    ParticlesPlaygroundConfiguration moved = configuration;
    const std::filesystem::path new_folder = json_path.parent_path();
    for (std::size_t index = 0; index < moved.get_geometries().size(); ++index)
    {
        GeometryDefinition geometry = moved.get_geometries().at(index);
        geometry.set_file(
            geometry_file_text(geometry_file_path(geometry, get_folder()), new_folder));
        moved.replace_geometry(index, std::move(geometry));
    }
    moved.write_file(json_path); // throws first: the file name does not change on error
    configuration = std::move(moved);
    file_path = json_path;
    modified = false;
}

std::string ConfigurationDocument::display_name() const
{
    return has_file() ? file_path.filename().string() : std::string(untitled_project_name);
}

void ConfigurationDocument::set_project_name(std::string name)
{
    if (name == configuration.get_project_name())
    {
        return;
    }
    configuration.set_project_name(std::move(name));
    modified = true;
}

std::size_t ConfigurationDocument::add_box()
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(free_box_name("box"));
    box.set_center_and_dimensions({0, 0, 0}, {1, 1, 1});
    configuration.add_box_region(std::move(box));
    modified = true;
    return configuration.get_box_regions().size() - 1;
}

std::size_t ConfigurationDocument::duplicate_box(std::size_t index)
{
    PlaygroundSmartBoxDefinition copy = configuration.get_box_regions().at(index);
    copy.set_name(free_box_name(copy.get_name() + " copy"));
    configuration.insert_box_region(index + 1, std::move(copy));
    modified = true;
    return index + 1;
}

void ConfigurationDocument::remove_box(std::size_t index)
{
    configuration.remove_box_region(index);
    modified = true;
}

void ConfigurationDocument::replace_box(std::size_t index, PlaygroundSmartBoxDefinition box)
{
    const PlaygroundSmartBoxDefinition &current = configuration.get_box_regions().at(index);
    const auto same = [](const Real3 &a, const Real3 &b)
    { return a.x == b.x && a.y == b.y && a.z == b.z; };
    if (box.get_name() == current.get_name() &&
        box.get_definition_mode() == current.get_definition_mode() &&
        same(box.get_box_lower_bounds(), current.get_box_lower_bounds()) &&
        same(box.get_box_upper_bounds(), current.get_box_upper_bounds()))
    {
        return; // nothing changed (e.g. the user only moved through the fields)
    }
    configuration.replace_box_region(index, std::move(box));
    modified = true;
}

void ConfigurationDocument::set_domain_name(std::string name)
{
    if (name == configuration.get_domain_name())
    {
        return;
    }
    configuration.set_domain_name(std::move(name));
    modified = true;
}

void ConfigurationDocument::set_domain_ruler_divisions(int divisions)
{
    if (divisions == configuration.get_domain_ruler_divisions())
    {
        return;
    }
    configuration.set_domain_ruler_divisions(divisions);
    modified = true;
}

void ConfigurationDocument::set_gravity(const Real3 &gravity)
{
    const Real3 &current = configuration.get_gravity();
    if (gravity.x == current.x && gravity.y == current.y && gravity.z == current.z)
    {
        return;
    }
    configuration.set_gravity(gravity);
    modified = true;
}

void ConfigurationDocument::set_maximum_expected_velocity(Real velocity)
{
    if (velocity == configuration.get_maximum_expected_velocity())
    {
        return;
    }
    configuration.set_maximum_expected_velocity(velocity);
    modified = true;
}

void ConfigurationDocument::set_kernel_type(KernelType type)
{
    if (type == configuration.get_kernel_type())
    {
        return;
    }
    configuration.set_kernel_type(type);
    modified = true;
}

void ConfigurationDocument::set_simulation_time(Real time)
{
    if (time == configuration.get_simulation_time())
    {
        return;
    }
    configuration.set_simulation_time(time);
    modified = true;
}

void ConfigurationDocument::set_output_interval(Real interval)
{
    if (interval == configuration.get_output_interval())
    {
        return;
    }
    configuration.set_output_interval(interval);
    modified = true;
}

void ConfigurationDocument::set_run_mode(RunMode mode)
{
    if (mode == configuration.get_run_mode())
    {
        return;
    }
    configuration.set_run_mode(mode);
    modified = true;
}

void ConfigurationDocument::set_particles_opacity(Real opacity)
{
    if (opacity == configuration.get_particles_opacity())
    {
        return;
    }
    configuration.set_particles_opacity(opacity);
    modified = true;
}

void ConfigurationDocument::set_particles_coloring(const ParticleColoring &coloring)
{
    if (normalized(coloring) == configuration.get_particles_coloring())
    {
        return;
    }
    configuration.set_particles_coloring(coloring);
    modified = true;
}

std::size_t ConfigurationDocument::add_volumetric_source()
{
    const auto &boxes = configuration.get_box_regions();
    if (boxes.empty())
    {
        throw std::runtime_error("a volumetric source needs a box region: add one first "
                                 "(right-click Regions)");
    }
    const auto &groups = configuration.get_particle_groups();
    if (groups.empty())
    {
        throw std::runtime_error("a volumetric source needs a particle group: add one first "
                                 "(right-click Particle Groups)");
    }
    // The first box region that is not the domain (the domain holds everything), else the domain
    const auto not_domain =
        std::find_if(boxes.begin(), boxes.end(), [this](const PlaygroundSmartBoxDefinition &box)
                     { return box.get_name() != configuration.get_domain_name(); });
    VolumetricSource source;
    source.set_name(free_source_name("source"));
    source.set_box_region(not_domain != boxes.end() ? not_domain->get_name()
                                                    : boxes.front().get_name());
    source.set_particle_group(groups.front().get_name());
    source.set_seed_point_at_center();
    configuration.add_volumetric_source(std::move(source));
    modified = true;
    return configuration.get_volumetric_sources().size() - 1;
}

void ConfigurationDocument::replace_volumetric_source(std::size_t index, VolumetricSource source)
{
    const VolumetricSource &current = configuration.get_volumetric_sources().at(index);
    const Real3 a = source.get_custom_seed_point();
    const Real3 b = current.get_custom_seed_point();
    const bool same_seed = source.get_seed_point_mode() == current.get_seed_point_mode() &&
                           (source.get_seed_point_mode() == SeedPointMode::center ||
                            (a.x == b.x && a.y == b.y && a.z == b.z));
    if (source.get_name() == current.get_name() &&
        source.get_box_region() == current.get_box_region() &&
        source.get_particle_group() == current.get_particle_group() && same_seed)
    {
        return; // nothing changed
    }
    configuration.replace_volumetric_source(index, std::move(source));
    modified = true;
}

void ConfigurationDocument::remove_volumetric_source(std::size_t index)
{
    configuration.remove_volumetric_source(index);
    modified = true;
}

namespace
{
Real &component(Real3 &vector, int axis)
{
    switch (axis)
    {
    case 0:
        return vector.x;
    case 1:
        return vector.y;
    case 2:
        return vector.z;
    default:
        throw std::out_of_range("axis must be 0, 1 or 2");
    }
}

bool same_box(const PlaygroundSmartBoxDefinition &a, const PlaygroundSmartBoxDefinition &b)
{
    const auto same = [](const Real3 &u, const Real3 &v)
    { return u.x == v.x && u.y == v.y && u.z == v.z; };
    return a.get_name() == b.get_name() && a.get_definition_mode() == b.get_definition_mode() &&
           same(a.get_box_lower_bounds(), b.get_box_lower_bounds()) &&
           same(a.get_box_upper_bounds(), b.get_box_upper_bounds());
}

bool same_source(const VolumetricSource &a, const VolumetricSource &b)
{
    const Real3 p = a.get_custom_seed_point();
    const Real3 q = b.get_custom_seed_point();
    return a.get_name() == b.get_name() && a.get_box_region() == b.get_box_region() &&
           a.get_particle_group() == b.get_particle_group() &&
           a.get_seed_point_mode() == b.get_seed_point_mode() &&
           (a.get_seed_point_mode() == SeedPointMode::center ||
            (p.x == q.x && p.y == q.y && p.z == q.z));
}
} // namespace

template <typename Change> void ConfigurationDocument::edit_copy(Change change)
{
    ParticlesPlaygroundConfiguration edited = configuration;
    if (change(edited)) // true when something changed
    {
        configuration = std::move(edited);
        modified = true;
    }
}

void ConfigurationDocument::set_box_vector_component(const std::vector<std::size_t> &boxes,
                                                     BoxVector vector, int axis, Real value)
{
    change_box_vector_component(boxes, vector, axis, [value](Real) { return value; });
}

void ConfigurationDocument::shift_box_vector_component(const std::vector<std::size_t> &boxes,
                                                       BoxVector vector, int axis, Real delta)
{
    change_box_vector_component(boxes, vector, axis, [delta](Real old) { return old + delta; });
}

void ConfigurationDocument::change_box_vector_component(const std::vector<std::size_t> &boxes,
                                                        BoxVector vector, int axis,
                                                        const std::function<Real(Real)> &new_value)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : boxes)
            {
                const PlaygroundSmartBoxDefinition &current = edited.get_box_regions().at(index);
                Real3 center = current.get_box_center();
                Real3 dimensions = current.get_box_dimensions();
                Real3 lower = current.get_box_lower_bounds();
                Real3 upper = current.get_box_upper_bounds();
                PlaygroundSmartBoxDefinition box = current;
                // Change the coordinate in the description it belongs to...
                switch (vector)
                {
                case BoxVector::center:
                    component(center, axis) = new_value(component(center, axis));
                    box.set_center_and_dimensions(center, dimensions);
                    break;
                case BoxVector::dimensions:
                    component(dimensions, axis) = new_value(component(dimensions, axis));
                    box.set_center_and_dimensions(center, dimensions);
                    break;
                case BoxVector::lower_limit:
                    component(lower, axis) = new_value(component(lower, axis));
                    box.set_box_bounds(lower, upper);
                    break;
                case BoxVector::upper_limit:
                    component(upper, axis) = new_value(component(upper, axis));
                    box.set_box_bounds(lower, upper);
                    break;
                }
                // ...then give the box back the way it was defined
                if (box.get_definition_mode() != current.get_definition_mode())
                {
                    if (current.get_definition_mode() == BoxDefinitionMode::center_and_dimensions)
                    {
                        box.set_center_and_dimensions(box.get_box_center(),
                                                      box.get_box_dimensions());
                    }
                    else
                    {
                        box.set_box_bounds(box.get_box_lower_bounds(), box.get_box_upper_bounds());
                    }
                }
                if (!same_box(box, current))
                {
                    edited.replace_box_region(index, std::move(box));
                    changed = true;
                }
            }
            return changed;
        });
}

void ConfigurationDocument::set_box_definition_mode(const std::vector<std::size_t> &boxes,
                                                    BoxDefinitionMode mode)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : boxes)
            {
                PlaygroundSmartBoxDefinition box = edited.get_box_regions().at(index);
                if (box.get_definition_mode() == mode)
                {
                    continue;
                }
                if (mode == BoxDefinitionMode::center_and_dimensions)
                {
                    box.set_center_and_dimensions(box.get_box_center(), box.get_box_dimensions());
                }
                else
                {
                    box.set_box_bounds(box.get_box_lower_bounds(), box.get_box_upper_bounds());
                }
                edited.replace_box_region(index, std::move(box));
                changed = true;
            }
            return changed;
        });
}

void ConfigurationDocument::set_sources_particle_group(const std::vector<std::size_t> &sources,
                                                       const std::string &group_name)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : sources)
            {
                VolumetricSource source = edited.get_volumetric_sources().at(index);
                if (source.get_particle_group() == group_name)
                {
                    continue;
                }
                source.set_particle_group(group_name);
                edited.replace_volumetric_source(index, std::move(source));
                changed = true;
            }
            return changed;
        });
}

void ConfigurationDocument::set_sources_box_region(const std::vector<std::size_t> &sources,
                                                   const std::string &box_name)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : sources)
            {
                VolumetricSource source = edited.get_volumetric_sources().at(index);
                if (source.get_box_region() == box_name)
                {
                    continue;
                }
                source.set_box_region(box_name);
                edited.replace_volumetric_source(index, std::move(source));
                changed = true;
            }
            return changed;
        });
}

void ConfigurationDocument::set_sources_seed_point_mode(const std::vector<std::size_t> &sources,
                                                        SeedPointMode mode)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : sources)
            {
                VolumetricSource source = edited.get_volumetric_sources().at(index);
                if (source.get_seed_point_mode() == mode)
                {
                    continue;
                }
                if (mode == SeedPointMode::center)
                {
                    source.set_seed_point_at_center();
                }
                else
                {
                    source.set_custom_seed_point(edited.get_seed_point(index));
                }
                edited.replace_volumetric_source(index, std::move(source));
                changed = true;
            }
            return changed;
        });
}

void ConfigurationDocument::set_sources_seed_point_component(
    const std::vector<std::size_t> &sources, int axis, Real value)
{
    change_sources_seed_point_component(sources, axis, [value](Real) { return value; });
}

void ConfigurationDocument::shift_sources_seed_point_component(
    const std::vector<std::size_t> &sources, int axis, Real delta)
{
    change_sources_seed_point_component(sources, axis, [delta](Real old) { return old + delta; });
}

void ConfigurationDocument::change_sources_seed_point_component(
    const std::vector<std::size_t> &sources, int axis, const std::function<Real(Real)> &new_value)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : sources)
            {
                const VolumetricSource &current = edited.get_volumetric_sources().at(index);
                Real3 point = edited.get_seed_point(index);
                component(point, axis) = new_value(component(point, axis));
                VolumetricSource source = current;
                source.set_custom_seed_point(point);
                if (!same_source(source, current))
                {
                    edited.replace_volumetric_source(index, std::move(source));
                    changed = true;
                }
            }
            return changed;
        });
}

void ConfigurationDocument::remove_items(const std::vector<std::size_t> &boxes,
                                         const std::vector<std::size_t> &sources,
                                         const std::vector<std::size_t> &fluid_materials,
                                         const std::vector<std::size_t> &solid_materials,
                                         const std::vector<std::size_t> &particle_groups,
                                         const std::vector<std::size_t> &geometries)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            // From the last to the first, so the indices still to remove stay valid
            std::vector<std::size_t> sorted_sources = sources;
            std::sort(sorted_sources.rbegin(), sorted_sources.rend());
            sorted_sources.erase(std::unique(sorted_sources.begin(), sorted_sources.end()),
                                 sorted_sources.end());
            for (const std::size_t index : sorted_sources)
            {
                edited.remove_volumetric_source(index);
            }
            std::vector<std::size_t> sorted_groups = particle_groups;
            std::sort(sorted_groups.rbegin(), sorted_groups.rend());
            sorted_groups.erase(std::unique(sorted_groups.begin(), sorted_groups.end()),
                                sorted_groups.end());
            for (const std::size_t index : sorted_groups)
            {
                edited.remove_particle_group(index);
            }
            std::vector<std::size_t> sorted_boxes = boxes;
            std::sort(sorted_boxes.rbegin(), sorted_boxes.rend());
            sorted_boxes.erase(std::unique(sorted_boxes.begin(), sorted_boxes.end()),
                               sorted_boxes.end());
            for (const std::size_t index : sorted_boxes)
            {
                edited.remove_box_region(index);
            }
            bool removed_material = false;
            for (const auto &[type, indices] : {
                     std::make_pair(MaterialType::fluid, fluid_materials),
                     std::make_pair(MaterialType::solid, solid_materials),
                 })
            {
                std::vector<std::size_t> sorted = indices;
                std::sort(sorted.rbegin(), sorted.rend());
                sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
                for (const std::size_t index : sorted)
                {
                    edited.remove_material(type, index);
                    removed_material = true;
                }
            }
            std::vector<std::size_t> sorted_geometries = geometries;
            std::sort(sorted_geometries.rbegin(), sorted_geometries.rend());
            sorted_geometries.erase(std::unique(sorted_geometries.begin(), sorted_geometries.end()),
                                    sorted_geometries.end());
            for (const std::size_t index : sorted_geometries)
            {
                edited.remove_geometry(index);
            }
            return !sorted_sources.empty() || !sorted_groups.empty() || !sorted_boxes.empty() ||
                   !sorted_geometries.empty() || removed_material;
        });
}

namespace
{
// The largest edge of an STL file, none if it cannot be read (the window then says why)
std::optional<Real> largest_edge_of(const std::filesystem::path &file)
{
    try
    {
        const Real largest = maximum_edge_length(read_stl_file(file));
        return largest > 0 ? std::optional<Real>(largest) : std::nullopt;
    }
    catch (const std::runtime_error &)
    {
        return std::nullopt;
    }
}
} // namespace

void ConfigurationDocument::set_geometries_maximum_edge_size(
    const std::vector<std::size_t> &geometries, Real value)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : geometries)
            {
                GeometryDefinition geometry = edited.get_geometries().at(index);
                if (geometry.get_maximum_edge_size() == value)
                {
                    continue;
                }
                geometry.set_maximum_edge_size(value); // throws if not greater than 0
                const ImportedGeometry imported =
                    import_geometry(geometry_file_path(geometry, get_folder()), value);
                if (!imported.warning.empty())
                {
                    throw std::runtime_error(
                        "geometry \"" + geometry.get_name() +
                        "\": the maximum edge size cannot be larger than the largest edge of the "
                        "file, " +
                        std::to_string(imported.original_maximum_edge) +
                        " m (triangles are never merged)");
                }
                edited.replace_geometry(index, std::move(geometry));
                changed = true;
            }
            return changed;
        });
}

std::string ConfigurationDocument::free_geometry_name(const std::string &base) const
{
    std::string name = base;
    for (int number = 2; configuration.find_geometry(name).has_value(); ++number)
    {
        name = base + " " + std::to_string(number);
    }
    return name;
}

std::size_t ConfigurationDocument::add_geometry(const std::filesystem::path &stl_path)
{
    const std::string stem = stl_path.stem().u8string();
    GeometryDefinition geometry;
    geometry.set_name(free_geometry_name(stem.empty() ? std::string("geometry") : stem));
    geometry.set_file(geometry_file_text(stl_path, get_folder()));
    geometry.set_maximum_edge_size(largest_edge_of(geometry_file_path(geometry, get_folder())));
    configuration.add_geometry(std::move(geometry));
    modified = true;
    return configuration.get_geometries().size() - 1;
}

void ConfigurationDocument::replace_geometry(std::size_t index, GeometryDefinition geometry)
{
    const GeometryDefinition &current = configuration.get_geometries().at(index);
    if (geometry.get_name() == current.get_name() && geometry.get_file() == current.get_file() &&
        geometry.get_maximum_edge_size() == current.get_maximum_edge_size())
    {
        return; // nothing changed
    }
    configuration.replace_geometry(index, std::move(geometry));
    modified = true;
}

void ConfigurationDocument::set_geometry_file(std::size_t index,
                                              const std::filesystem::path &stl_path)
{
    GeometryDefinition geometry = configuration.get_geometries().at(index);
    geometry.set_file(geometry_file_text(stl_path, get_folder()));
    geometry.set_maximum_edge_size(largest_edge_of(geometry_file_path(geometry, get_folder())));
    replace_geometry(index, std::move(geometry));
}

std::size_t ConfigurationDocument::add_material(MaterialType type)
{
    MaterialDefinition material(type);
    if (type == MaterialType::fluid)
    {
        material.set_name(free_material_name("fluid"));
        material.set_density(1000);
        material.set_viscosity(0.001);
    }
    else
    {
        material.set_name(free_material_name("solid"));
        material.set_density(2500);
    }
    configuration.add_material(std::move(material));
    modified = true;
    return configuration.get_materials(type).size() - 1;
}

void ConfigurationDocument::replace_material(MaterialType type, std::size_t index,
                                             MaterialDefinition material)
{
    const MaterialDefinition &current = configuration.get_materials(type).at(index);
    if (material.get_name() == current.get_name() &&
        material.get_density() == current.get_density() &&
        material.get_viscosity() == current.get_viscosity())
    {
        return; // nothing changed
    }
    configuration.replace_material(type, index, std::move(material));
    modified = true;
}

void ConfigurationDocument::set_materials_property(MaterialType type,
                                                   const std::vector<std::size_t> &materials,
                                                   MaterialProperty property, Real value)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : materials)
            {
                MaterialDefinition material = edited.get_materials(type).at(index);
                const Real old_value = property == MaterialProperty::density
                                           ? material.get_density()
                                           : material.get_viscosity();
                if (old_value == value)
                {
                    continue;
                }
                if (property == MaterialProperty::density)
                {
                    material.set_density(value);
                }
                else
                {
                    material.set_viscosity(value); // a solid: std::logic_error
                }
                edited.replace_material(type, index, std::move(material));
                changed = true;
            }
            return changed;
        });
}

std::string ConfigurationDocument::free_material_name(const std::string &base) const
{
    if (!configuration.find_material(base).has_value())
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        std::string candidate = base + " " + std::to_string(number);
        if (!configuration.find_material(candidate).has_value())
        {
            return candidate;
        }
    }
}

std::size_t ConfigurationDocument::add_particle_group()
{
    const auto &fluids = configuration.get_materials(MaterialType::fluid);
    const auto &solids = configuration.get_materials(MaterialType::solid);
    if (fluids.empty() && solids.empty())
    {
        throw std::runtime_error("a particle group needs a material: add one first "
                                 "(right-click Materials)");
    }
    ParticleGroupDefinition group;
    group.set_name(free_particle_group_name("particle group"));
    group.set_size(0.01);
    group.set_kernel_factor(1.3);
    group.set_material(!fluids.empty() ? fluids.front().get_name() : solids.front().get_name());
    configuration.add_particle_group(std::move(group));
    modified = true;
    return configuration.get_particle_groups().size() - 1;
}

void ConfigurationDocument::replace_particle_group(std::size_t index, ParticleGroupDefinition group)
{
    const ParticleGroupDefinition &current = configuration.get_particle_groups().at(index);
    if (group.get_name() == current.get_name() && group.get_size() == current.get_size() &&
        group.get_kernel_factor() == current.get_kernel_factor() &&
        group.get_material() == current.get_material())
    {
        return; // nothing changed
    }
    configuration.replace_particle_group(index, std::move(group));
    modified = true;
}

void ConfigurationDocument::set_particle_groups_property(const std::vector<std::size_t> &groups,
                                                         ParticleGroupProperty property, Real value)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : groups)
            {
                ParticleGroupDefinition group = edited.get_particle_groups().at(index);
                const Real old_value = property == ParticleGroupProperty::size
                                           ? group.get_size()
                                           : group.get_kernel_factor();
                if (old_value == value)
                {
                    continue;
                }
                if (property == ParticleGroupProperty::size)
                {
                    group.set_size(value);
                }
                else
                {
                    group.set_kernel_factor(value);
                }
                edited.replace_particle_group(index, std::move(group));
                changed = true;
            }
            return changed;
        });
}

void ConfigurationDocument::set_particle_groups_material(const std::vector<std::size_t> &groups,
                                                         const std::string &material_name)
{
    edit_copy(
        [&](ParticlesPlaygroundConfiguration &edited)
        {
            bool changed = false;
            for (const std::size_t index : groups)
            {
                ParticleGroupDefinition group = edited.get_particle_groups().at(index);
                if (group.get_material() == material_name)
                {
                    continue;
                }
                group.set_material(material_name);
                edited.replace_particle_group(index, std::move(group));
                changed = true;
            }
            return changed;
        });
}

std::string ConfigurationDocument::free_particle_group_name(const std::string &base) const
{
    if (!configuration.find_particle_group(base).has_value())
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        std::string candidate = base + " " + std::to_string(number);
        if (!configuration.find_particle_group(candidate).has_value())
        {
            return candidate;
        }
    }
}

std::string ConfigurationDocument::free_source_name(const std::string &base) const
{
    if (!configuration.find_volumetric_source(base).has_value())
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        std::string candidate = base + " " + std::to_string(number);
        if (!configuration.find_volumetric_source(candidate).has_value())
        {
            return candidate;
        }
    }
}

std::string ConfigurationDocument::free_box_name(const std::string &base) const
{
    if (!configuration.find_box_region(base).has_value())
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        std::string candidate = base + " " + std::to_string(number);
        if (!configuration.find_box_region(candidate).has_value())
        {
            return candidate;
        }
    }
}
