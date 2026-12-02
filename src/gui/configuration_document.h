#pragma once

#include <configuration/particles_playground_configuration.h>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

// What the user interface edits: a configuration plus the file it belongs to and whether it has
// unsaved changes. No Qt in here, so all of this is tested without opening a window.
//
// Every edit either succeeds (and marks the document as modified) or throws and changes
// nothing; the window shows the error message and reloads its fields from the document.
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
    // region that is not the domain (or the domain if it is the only box), with its seed point
    // at the center; returns its index. Throws std::runtime_error if there are no box regions.
    std::size_t add_volumetric_source();
    // Does nothing if the source is the same as the current one.
    void replace_volumetric_source(std::size_t index, VolumetricSource source);
    void remove_volumetric_source(std::size_t index);

    // First name of the form "<base>", "<base> 2", "<base> 3", ... that no box uses.
    [[nodiscard]] std::string free_box_name(const std::string &base) const;
    // Same, for the names of the volumetric sources.
    [[nodiscard]] std::string free_source_name(const std::string &base) const;

  private:
    ParticlesPlaygroundConfiguration configuration;
    std::filesystem::path file_path;
    bool modified{false};
    std::vector<std::string> added_defaults;
};
