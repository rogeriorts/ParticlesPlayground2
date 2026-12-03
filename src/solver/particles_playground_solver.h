#pragma once

#include <configuration/particles_playground_configuration.h>
#include <data/playground_smart_box_definition.h>
#include <filesystem>
#include <solver/io_manager.h>
#include <solver/particle_initialization_helper.h>
#include <solver/quantities_manager.h>
#include <string>
#include <vector>

// Heart of the software. It takes a configuration (from a file or from memory) and initializes
// the simulation from it: for now, the initialization creates the particles of the volumetric
// sources and writes them as the output of time zero.
//
// Its data is in a QuantitiesManager (the quantities of quantity_table, e.g. PARTICLE_POSITIONS
// in the scope PARTICLE_DATA), which a PlaygroundIOManager writes to the project folder:
// outputs/output<index>.h5 and outputs/timeset.h5. It is not copyable (it owns CPU and GPU
// memory).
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
    // edited in the user interface). The data of an earlier initialization is removed (the
    // files it wrote stay).
    void set_configuration(const ParticlesPlaygroundConfiguration &new_configuration);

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

    // --- results --------------------------------------------------------------------
    // The folder of the results of this project: the outputs go in <folder>/outputs, which is
    // created if needed (std::runtime_error if it cannot be).
    void set_project_folder(const std::filesystem::path &folder);
    [[nodiscard]] const PlaygroundIOManager &get_io_manager() const
    {
        return io_manager;
    }

    // --- initialization ------------------------------------------------------------
    // Prepares the simulation, as initialize() of the original:
    //   1. the particles of every volumetric source, in the order of the sources, are made on
    //      temporary arrays (ParticleInitializationHelper; see fill_volumetric_source in
    //      solver/volumetric_source_filling.h: the lattice of the size of its particle group,
    //      from its seed point to the faces of its box region),
    //   2. PARTICLE_DATA gets the number of particles, and each array is copied into its
    //      quantity (PARTICLE_POSITIONS, PARTICLE_SIZES, PARTICLE_GROUP_IDS) on the CPU,
    //   3. they are written as the output of time zero: write_output(0) gives
    //      outputs/output0.h5 and outputs/timeset.h5 = { 0 }.
    // Needs a project folder (std::logic_error otherwise). Throws std::runtime_error if there
    // are more than 32767 particle groups (the ids are 16-bit, as in the original) or a file
    // cannot be written; the solver is then not initialized.
    void initialize();
    [[nodiscard]] bool is_initialized() const
    {
        return initialized;
    }

    // Writes an output: `time` (s) is added to the timeset, and the quantities are written to
    // output<index>.h5, index = its position in the timeset, then the whole timeset to
    // timeset.h5. The same routine writes every output (time zero at initialization, the next
    // ones during the simulation). Returns the index.
    int write_output(Real time);

    // The simulated time of every output written since the initialization, in s
    [[nodiscard]] const std::vector<Real> &get_timeset() const
    {
        return timeset;
    }

    // The quantities of the simulation
    [[nodiscard]] const QuantitiesManager &get_quantities() const
    {
        return quantities;
    }
    [[nodiscard]] QuantitiesManager &get_quantities()
    {
        return quantities;
    }
    [[nodiscard]] std::size_t get_number_of_particles() const
    {
        return quantities.get_scope_size(QuantityScope::particle_data);
    }

  private:
    // Step 1 of initialize(): the particles of every volumetric source, on the helper arrays
    void initialize_volumetric_sources(ParticleInitializationHelper &helper) const;

    ParticlesPlaygroundConfiguration configuration;
    QuantitiesManager quantities;
    PlaygroundIOManager io_manager;
    std::vector<Real> timeset;
    bool initialized{false};
    std::string project_name;
    std::vector<PlaygroundSmartBoxDefinition> box_regions;
    PlaygroundSmartBoxDefinition domain;
};
