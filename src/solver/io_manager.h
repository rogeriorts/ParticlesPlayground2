#pragma once

#include <cstdint>
#include <data/math_operations.h>
#include <filesystem>
#include <solver/quantities_manager.h>
#include <string>
#include <vector>

// Whether a project folder is opened to write results or to read them
enum class IOMode : std::uint8_t
{
    read,
    write,
};

// Writes and reads the results of a simulation, in HDF5, as the PlaygroundIOManager of the
// original ParticlesPlayground and with the same files:
//
//   <project folder>/outputs/output<index>.h5   one file per output
//       a group per scope (e.g. "PARTICLE_DATA") with a dataset per quantity saved on disk
//       (e.g. "PARTICLE_POSITIONS"), one entry per item of the scope. Real3 is the compound
//       { x, y, z }.
//   <project folder>/outputs/timeset.h5         the time of every output
//       the dataset "timeset": entry i is the simulated time of output<i>.h5, in s.
//
// The writing is generic: write_output writes every enabled quantity of quantity_table that is
// saved on disk, whatever it is, so new quantities need no new writing code. Reading is
// generic the same way. File names are given to HDF5 in UTF-8. Every HDF5 error becomes a
// std::runtime_error that names the file and the reason.
class PlaygroundIOManager
{
  public:
    static constexpr const char *outputs_folder_name = "outputs";
    static constexpr const char *timeset_file_name = "timeset.h5";
    static constexpr const char *timeset_dataset_name = "timeset";

    // To write: creates the project folder and its outputs folder if needed. To read: they must
    // exist (std::runtime_error otherwise).
    void set_project_folder(const std::filesystem::path &folder, IOMode io_mode);
    [[nodiscard]] bool has_project_folder() const
    {
        return !project_folder.empty();
    }
    [[nodiscard]] const std::filesystem::path &get_project_folder() const
    {
        return project_folder;
    }
    [[nodiscard]] std::filesystem::path get_outputs_folder() const;
    // <project folder>/outputs/output<index>.h5
    [[nodiscard]] std::filesystem::path get_output_path(int index) const;
    // <project folder>/outputs/timeset.h5
    [[nodiscard]] std::filesystem::path get_timeset_path() const;

    // Writes output<index>.h5 from the CPU copy of every enabled quantity saved on disk, grouped
    // by scope, replacing an older file. Throws std::runtime_error if a quantity is only on the
    // GPU (copy it to the CPU first) or the file cannot be written.
    void write_output(const QuantitiesManager &quantities, int index) const;

    // Reads output<index>.h5 into `quantities`, which is reset first: each scope gets the size of
    // its datasets, and every quantity of the file is enabled on the CPU with its data. Throws
    // std::runtime_error if the file cannot be read, PARTICLE_DATA/PARTICLE_POSITIONS is
    // missing, a dataset has another type or the datasets of a scope differ in length.
    void read_output(int index, QuantitiesManager &quantities) const;

    // Writes timeset.h5 (the time of each output, in s), replacing an older file
    void write_timeset(const std::vector<Real> &times) const;
    [[nodiscard]] std::vector<Real> read_timeset() const;

  private:
    void require_project_folder() const;

    std::filesystem::path project_folder;
};
