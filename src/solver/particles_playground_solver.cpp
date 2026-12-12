#include <solver/particles_playground_solver.h>

#include <kernels/particle_motion.h>
#include <solver/geometry_import.h>
#include <solver/neighbor_search.h>
#include <solver/sph_density.h>
#include <solver/timestep.h>
#include <solver/triangle_mesh.h>
#include <solver/volumetric_source_filling.h>

#include <algorithm>
#include <cmath>

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

void ParticlesPlaygroundSolver::read_configuration_file(const std::filesystem::path &json_path)
{
    // read_file throws before anything here is changed, so on error the solver keeps the state
    // it had before the call.
    set_configuration(ParticlesPlaygroundConfiguration::read_file(json_path));
    geometry_folder = json_path.parent_path();
}

void ParticlesPlaygroundSolver::set_configuration(
    const ParticlesPlaygroundConfiguration &new_configuration)
{
    // Copies first, assignments last: nothing changes if a copy fails.
    ParticlesPlaygroundConfiguration configuration_copy = new_configuration;
    std::string new_project_name = new_configuration.get_project_name();
    std::vector<PlaygroundSmartBoxDefinition> new_box_regions = new_configuration.get_box_regions();
    PlaygroundSmartBoxDefinition new_domain = new_configuration.get_domain_box();

    configuration = std::move(configuration_copy);
    initialized = false;
    quantities.reset();
    timeset.clear();
    project_name = std::move(new_project_name);
    box_regions = std::move(new_box_regions);
    domain = std::move(new_domain);
}

void ParticlesPlaygroundSolver::set_project_folder(const std::filesystem::path &folder)
{
    io_manager.set_project_folder(folder, IOMode::write);
}

void ParticlesPlaygroundSolver::initialize_volumetric_sources(
    ParticleInitializationHelper &helper) const
{
    // The configuration keeps its references valid: every source has an existing box region
    // and particle group
    const auto &sources = configuration.get_volumetric_sources();
    for (std::size_t index = 0; index < sources.size(); ++index)
    {
        const VolumetricSource &source = sources.at(index);
        const auto box_index = configuration.find_box_region(source.get_box_region());
        const auto group_index = configuration.find_particle_group(source.get_particle_group());
        if (!box_index.has_value() || !group_index.has_value())
        {
            throw std::logic_error("the volumetric source \"" + source.get_name() +
                                   "\" refers to a missing box region or particle group");
        }
        if (*group_index > static_cast<std::size_t>(std::numeric_limits<std::int16_t>::max()))
        {
            throw std::runtime_error("initialization: there can be at most 32767 particle groups");
        }
        const ParticleGroupDefinition &group = configuration.get_particle_groups().at(*group_index);
        fill_volumetric_source(configuration.get_box_regions().at(*box_index),
                               configuration.get_seed_point(index), group.get_size(),
                               static_cast<std::int16_t>(*group_index), helper);
    }
}

namespace
{
// Enables PARTICLE_IS_ACTIVE on the CPU with every particle active (1)
void enable_all_particles_active(QuantitiesManager &quantities)
{
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    std::fill_n(active, quantities.get_scope_size(QuantityScope::particle_data), true);
}
} // namespace

void ParticlesPlaygroundSolver::initialize()
{
    if (!io_manager.has_project_folder())
    {
        throw std::logic_error("initialization: set the project folder first");
    }
    initialized = false;

    // The geometries first: a wrong one stops the initialization before anything is written
    const std::vector<std::string> geometry_errors = store_project_geometries(
        configuration.get_geometries(), geometry_folder, io_manager.get_project_folder());
    if (!geometry_errors.empty())
    {
        throw std::runtime_error(geometry_errors.front());
    }

    // 1. the particles, on temporary arrays
    ParticleInitializationHelper helper;
    initialize_volumetric_sources(helper);

    // 2. registered and copied into the quantities manager
    quantities.reset();
    quantities.set_scope_size(QuantityScope::particle_data, number_of_particles(helper));
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_positions,
                                                    helper.particle_positions, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_sizes, helper.particle_sizes,
                                                    RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_ids,
                                                    helper.particle_group_ids, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_velocities,
                                                    helper.particle_velocities, RunMode::cpu);
    enable_all_particles_active(quantities);
    enable_particle_group_quantities();
    enable_geometry_quantities();

    // 3. the neighbors and the densities (the data is on the CPU)
    check_and_prepare_simulation(RunMode::cpu);
    search_neighbors_and_calculate_densities(RunMode::cpu);

    // 4. written to disk as the output of time zero
    timeset.clear();
    write_output(0.0);
    initialized = true;
}

void ParticlesPlaygroundSolver::enable_geometry_quantities()
{
    std::vector<std::vector<Triangle>> geometries;
    for (const GeometryDefinition &geometry : configuration.get_geometries())
    {
        geometries.push_back(import_geometry(geometry_file_path(geometry, geometry_folder),
                                             geometry.get_maximum_edge_size())
                                 .triangles);
    }
    const TriangleMesh mesh = make_geometry_mesh(geometries);
    if (mesh.triangles.empty())
    {
        return;
    }
    quantities.set_scope_size(QuantityScope::triangle_data, mesh.triangles.size());
    quantities.set_scope_size(QuantityScope::vertex_data, mesh.vertices.size());
    quantities.enable_quantity_and_copy_from_source(Quantity::triangles, mesh.triangles,
                                                    RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::vertex_coordinates, mesh.vertices,
                                                    RunMode::cpu);
}

void ParticlesPlaygroundSolver::enable_particle_group_quantities()
{
    const auto &groups = configuration.get_particle_groups();
    std::vector<Real> smoothing_lengths;
    std::vector<Real> masses;
    smoothing_lengths.reserve(groups.size());
    masses.reserve(groups.size());
    for (const ParticleGroupDefinition &group : groups)
    {
        // The configuration keeps the material of every particle group
        const auto material = configuration.find_material(group.get_material());
        if (!material.has_value())
        {
            throw std::logic_error("the particle group \"" + group.get_name() +
                                   "\" refers to a missing material");
        }
        const Real density =
            configuration.get_materials(material->first).at(material->second).get_density();
        const Real size = group.get_size();
        smoothing_lengths.push_back(group.get_smoothing_length());
        masses.push_back(density * size * size * size);
    }
    for (const Quantity quantity :
         {Quantity::particle_group_smoothing_lengths, Quantity::particle_group_masses})
    {
        if (quantities.is_enabled(quantity))
        {
            quantities.disable_quantity(quantity);
        }
    }
    quantities.set_scope_size(QuantityScope::particle_group_data, groups.size());
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_smoothing_lengths,
                                                    smoothing_lengths, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_masses, masses,
                                                    RunMode::cpu);
}

void ParticlesPlaygroundSolver::check_and_prepare_simulation(RunMode run_mode)
{
    prepare_neighbor_search(quantities, run_mode);
    prepare_particle_densities(quantities, run_mode);
}

void ParticlesPlaygroundSolver::search_neighbors_and_calculate_densities(RunMode run_mode)
{
    const KernelType kernel_type = configuration.get_kernel_type();
    const NeighborSearchSummary neighbors =
        search_particle_neighbors(quantities, run_mode, kernel_type);
    calculate_particle_densities(quantities, run_mode, kernel_type, neighbors.number_of_pairs);
}

int ParticlesPlaygroundSolver::write_output(Real time)
{
    const int index = static_cast<int>(timeset.size());
    std::vector<Real> new_timeset = timeset;
    new_timeset.push_back(time);
    io_manager.write_output(quantities, index);
    io_manager.write_timeset(new_timeset);
    timeset = std::move(new_timeset); // only once both files are written
    return index;
}

namespace
{
// Copies every enabled quantity to the GPU, or back to the CPU
void copy_quantities(QuantitiesManager &quantities, RunMode destination)
{
    for (const QuantityInfo &info : quantity_table)
    {
        if (!quantities.is_enabled(info.quantity))
        {
            continue;
        }
        if (destination == RunMode::gpu)
        {
            quantities.copy_quantity_to_gpu(info.quantity);
        }
        else if (info.saved_on_disk)
        {
            quantities.copy_quantity_to_cpu(info.quantity);
        }
    }
}
} // namespace

SimulationSummary
ParticlesPlaygroundSolver::start_simulation(const SimulationProgressCallback &on_output)
{
    if (!io_manager.has_project_folder())
    {
        throw std::logic_error("simulation: set the project folder first");
    }
    initialized = false;

    // 1. the initial data and the timeset, from disk
    std::vector<Real> times;
    try
    {
        times = io_manager.read_timeset();
        if (times.empty())
        {
            throw std::runtime_error("the timeset has no output");
        }
        io_manager.read_output(0, quantities);
    }
    catch (const std::runtime_error &error)
    {
        throw std::runtime_error(std::string("simulation: cannot read the initial data (press "
                                             "Initialize Simulation first): ") +
                                 error.what());
    }
    const std::size_t number_of_particles = get_number_of_particles();
    if (!quantities.is_enabled(Quantity::particle_velocities))
    {
        quantities.enable_quantity<Real3>(Quantity::particle_velocities, RunMode::cpu);
    }
    if (!quantities.is_enabled(Quantity::particle_is_active)) // an output of an older version
    {
        enable_all_particles_active(quantities);
    }
    enable_particle_group_quantities();
    timeset = {times.front()};

    // 2. on the GPU, every quantity goes to the device
    const RunMode run_mode = configuration.get_run_mode();
    if (run_mode == RunMode::gpu)
    {
        copy_quantities(quantities, RunMode::gpu);
    }
    check_and_prepare_simulation(run_mode); // before the first step
    initialized = true;
    void **data_bag = quantities.get_data_bag(run_mode);

    // 3. the loop
    const Real3 gravity = configuration.get_gravity();
    const bool has_domain = domain.get_is_defined(); // without a domain, nothing is removed
    const Real3 domain_lower_bounds = domain.get_box_lower_bounds();
    const Real3 domain_upper_bounds = domain.get_box_upper_bounds();
    const Real gravity_size = norm(gravity);
    const Real start_time = timeset.front();
    const Real end_time = configuration.get_simulation_time();
    const Real interval = configuration.get_output_interval();
    // Two times this close are the same time (the timestep is shortened to land on them)
    const Real tolerance = 1e-9 * interval;

    SimulationSummary summary;
    Real time = start_time;
    int output_index = 0;
    while (time < end_time - tolerance)
    {
        const Real next_output_time = start_time + (interval * (output_index + 1));
        Real timestep = calculate_timestep(
            configuration, launch_maximum_speed(data_bag, run_mode, number_of_particles),
            gravity_size);
        timestep = std::min({timestep, next_output_time - time, end_time - time});

        launch_update_velocities_with_gravity_step(data_bag, run_mode, number_of_particles,
                                                   timestep, gravity);
        launch_update_positions_step(data_bag, run_mode, number_of_particles, timestep);
        if (has_domain) // particles that left the domain are removed
        {
            launch_deactivate_particles_outside_domain_step(
                data_bag, run_mode, number_of_particles, domain_lower_bounds, domain_upper_bounds);
        }
        time += timestep;
        ++summary.number_of_steps;

        if (std::abs(time - next_output_time) <= tolerance)
        {
            time = next_output_time; // exactly the multiple of the output interval
            search_neighbors_and_calculate_densities(run_mode);
            if (run_mode == RunMode::gpu)
            {
                copy_quantities(quantities, RunMode::cpu);
            }
            output_index = write_output(time);
            ++summary.outputs_written;
            if (on_output)
            {
                SimulationProgress progress;
                progress.time = time;
                progress.simulation_time = end_time;
                progress.output_index = output_index;
                progress.number_of_steps = summary.number_of_steps;
                if (!on_output(progress))
                {
                    summary.stopped = true;
                    break;
                }
            }
        }
        else if (std::abs(time - end_time) <= tolerance)
        {
            time = end_time;
        }
    }
    if (run_mode == RunMode::gpu)
    {
        copy_quantities(quantities, RunMode::cpu); // the CPU copies show the end state
    }
    summary.final_time = time;
    return summary;
}
