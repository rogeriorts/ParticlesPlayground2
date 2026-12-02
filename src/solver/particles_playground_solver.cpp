#include <solver/particles_playground_solver.h>

#include <utility>

void ParticlesPlaygroundSolver::read_configuration_file(const std::filesystem::path &json_path)
{
    // read_file throws before anything here is changed, so on error the solver keeps the state
    // it had before the call.
    set_configuration(ParticlesPlaygroundConfiguration::read_file(json_path));
}

void ParticlesPlaygroundSolver::set_configuration(
    const ParticlesPlaygroundConfiguration &configuration)
{
    // Copies first, assignments last: nothing changes if a copy fails.
    std::string new_project_name = configuration.get_project_name();
    std::vector<PlaygroundSmartBoxDefinition> new_box_regions = configuration.get_box_regions();
    PlaygroundSmartBoxDefinition new_domain = configuration.get_domain_box();

    project_name = std::move(new_project_name);
    box_regions = std::move(new_box_regions);
    domain = std::move(new_domain);
}
