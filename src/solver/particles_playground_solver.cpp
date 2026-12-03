#include <solver/particles_playground_solver.h>

#include <solver/volumetric_source_filling.h>

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

void ParticlesPlaygroundSolver::read_configuration_file(const std::filesystem::path &json_path)
{
    // read_file throws before anything here is changed, so on error the solver keeps the state
    // it had before the call.
    set_configuration(ParticlesPlaygroundConfiguration::read_file(json_path));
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

void ParticlesPlaygroundSolver::initialize()
{
    if (!io_manager.has_project_folder())
    {
        throw std::logic_error("initialization: set the project folder first");
    }
    initialized = false;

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

    // 3. written to disk as the output of time zero
    timeset.clear();
    write_output(0.0);
    initialized = true;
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
