#pragma once

#include <configuration/particles_playground_configuration.h>
#include <data/playground_smart_box_definition.h>
#include <filesystem>
#include <functional>
#include <solver/io_manager.h>
#include <solver/particle_initialization_helper.h>
#include <solver/quantities_manager.h>
#include <string>
#include <vector>

// Where a running simulation is, given to the progress callback of start_simulation
struct SimulationProgress
{
    Real time{0};            // simulated time reached, in s
    Real simulation_time{0}; // where it ends, in s
    int output_index{0};     // the last output written
    std::size_t number_of_steps{0};
};

// What a simulation did
struct SimulationSummary
{
    std::size_t number_of_steps{0};
    int outputs_written{0}; // after the initial output
    Real final_time{0};     // in s
    bool stopped{false};    // stopped by the progress callback before its end
};

// Called after each output written; returning false stops the simulation
using SimulationProgressCallback = std::function<bool(const SimulationProgress &)>;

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

    // The folder the relative STL paths of the geometries are taken from: the folder of the
    // configuration file (read_configuration_file sets it).
    void set_geometry_folder(std::filesystem::path folder)
    {
        geometry_folder = std::move(folder);
    }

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
    //      quantity (PARTICLE_POSITIONS, PARTICLE_SIZES, PARTICLE_GROUP_IDS) on the CPU, and the
    //      triangles of the geometries into TRIANGLES and VERTEX_COORDINATES,
    //   (before them, the original and the simulation geometry of every geometry are stored in
    //   the project folder, store_project_geometries; a geometry that cannot be imported is a
    //   std::runtime_error)
    //   3. the neighbors are searched (on the CPU) for NUMBER_OF_NEIGHBORS, and the density
    //      of the particles calculated from them (PARTICLE_CALCULATED_DENSITIES), and
    //   4. they are written as the output of time zero: write_output(0) gives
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

    // --- simulation ----------------------------------------------------------------
    // Runs the simulation, from start_simulation of the original ParticlesPlayground:
    //   1. the initial data and the timeset are read from the project folder (output0.h5 and
    //      timeset.h5, written by initialize()); without velocities the particles are at rest,
    //   2. in GPU run mode (solver > run_mode), every quantity is copied to the GPU,
    //   3. then, until the time reaches the simulation time (solver > simulation_time), each step
    //      a. computes the timestep (calculate_timestep, with the largest speed of the
    //         particles and the size of the gravity), shortened so that it lands exactly on
    //         the next multiple of the output interval and on the end,
    //      b. updates the velocities with the gravity, then
    //      c. the positions with the new velocities (semi-implicit Euler),
    //      d. and when the time is a multiple of the output interval (solver > output_interval),
    //         searches the neighbors (search_particle_neighbors, on the side of the run mode:
    //         NUMBER_OF_NEIGHBORS), calculates the densities (calculate_particle_densities:
    //         PARTICLE_CALCULATED_DENSITIES), copies the quantities back to the CPU (GPU run
    //         mode) and
    //         writes them with write_output(time): output<n>.h5, and the time added to
    //         timeset.h5.
    // The time starts at the time of output 0, and outputs 1, 2, ... of an earlier run are
    // replaced. `on_output` (optional) is called after each output; returning false stops.
    // Needs a project folder (std::logic_error). Throws std::runtime_error if the initial
    // files cannot be read (initialize first), if no particle group is of a fluid material (no
    // timestep), or if a step or a file fails.
    SimulationSummary start_simulation(const SimulationProgressCallback &on_output = {});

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
    // TRIANGLE_DATA and VERTEX_DATA: the simulation triangles of the geometries, in their order,
    // with their vertices (make_geometry_mesh), on the CPU. Nothing without geometries.
    void enable_geometry_quantities();
    // PARTICLE_GROUP_DATA gets one entry per particle group, PARTICLE_GROUP_SMOOTHING_LENGTHS
    // their smoothing lengths (for the search) and PARTICLE_GROUP_MASSES the mass of one of
    // their particles, density of the material x size^3 (for the density), on the CPU
    void enable_particle_group_quantities();
    // Everything the steps of a run need, checked and made once, on the side of `run_mode`,
    // before the first of them: the steps themselves do not check (std::logic_error for a
    // missing quantity, std::runtime_error for too many particles)
    void check_and_prepare_simulation(RunMode run_mode);
    // The neighbor search, then the densities from its pairs, on the side of `run_mode`
    void search_neighbors_and_calculate_densities(RunMode run_mode);

    ParticlesPlaygroundConfiguration configuration;
    QuantitiesManager quantities;
    PlaygroundIOManager io_manager;
    std::vector<Real> timeset;
    bool initialized{false};
    std::filesystem::path geometry_folder;
    std::string project_name;
    std::vector<PlaygroundSmartBoxDefinition> box_regions;
    PlaygroundSmartBoxDefinition domain;
};
