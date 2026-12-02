#include <gui/configuration_document.h>

#include <algorithm>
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
    configuration.write_file(json_path); // throws first: the file name does not change on error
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

std::size_t ConfigurationDocument::add_volumetric_source()
{
    const auto &boxes = configuration.get_box_regions();
    if (boxes.empty())
    {
        throw std::runtime_error("a volumetric source needs a box region: add one first "
                                 "(right-click Regions)");
    }
    // The first box region that is not the domain (the domain holds everything), else the domain
    const auto not_domain =
        std::find_if(boxes.begin(), boxes.end(), [this](const PlaygroundSmartBoxDefinition &box)
                     { return box.get_name() != configuration.get_domain_name(); });
    VolumetricSource source;
    source.set_name(free_source_name("source"));
    source.set_box_region(not_domain != boxes.end() ? not_domain->get_name()
                                                    : boxes.front().get_name());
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
        source.get_box_region() == current.get_box_region() && same_seed)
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
