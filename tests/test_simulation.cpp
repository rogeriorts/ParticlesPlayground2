#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cuda_runtime_api.h>
#include <filesystem>
#include <kernels/particle_motion.h>
#include <solver/io_manager.h>
#include <solver/particles_playground_solver.h>
#include <stdexcept>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace fs = std::filesystem;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
bool has_gpu()
{
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

// An empty folder of this test in the temporary folder
fs::path scratch_folder(const std::string &name)
{
    const fs::path folder = fs::temp_directory_path() / "ppg2_simulation" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

// A column of water of 0.1 m (9 x 9 x 9 = 729 particles of 0.01 m) falling for 0.1 s, with an
// output every 0.02 s
ParticlesPlaygroundConfiguration falling_column(RunMode run_mode)
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("falling column");
    PlaygroundSmartBoxDefinition column;
    column.set_name("column");
    column.set_box_bounds(vector(0, 1, 0), vector(0.1, 1.1, 0.1));
    configuration.add_box_region(column);
    MaterialDefinition water(MaterialType::fluid);
    water.set_name("water");
    water.set_density(1000);
    water.set_viscosity(0.001);
    configuration.add_material(water);
    ParticleGroupDefinition group;
    group.set_name("water particles");
    group.set_size(0.01);
    group.set_kernel_factor(1.3);
    group.set_material("water");
    configuration.add_particle_group(group);
    VolumetricSource source;
    source.set_name("column");
    source.set_box_region("column");
    source.set_particle_group("water particles");
    configuration.add_volumetric_source(source);
    configuration.set_simulation_time(0.1);
    configuration.set_output_interval(0.02);
    configuration.set_run_mode(run_mode);
    return configuration;
}

// A solver of `configuration`, initialized in a new project folder
void initialize(ParticlesPlaygroundSolver &solver,
                const ParticlesPlaygroundConfiguration &configuration,
                const std::string &folder_name)
{
    solver.set_configuration(configuration);
    solver.set_project_folder(scratch_folder(folder_name) / "project");
    solver.initialize();
}

// Three particles, the third one removed (not active), for the steps
void three_particles(QuantitiesManager &quantities, RunMode run_mode)
{
    quantities.set_scope_size(QuantityScope::particle_data, 3);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions,
        std::vector<Real3>{vector(0, 0, 0), vector(1, 2, 3), vector(5, 5, 5)}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_velocities,
        std::vector<Real3>{vector(0, 0, 0), vector(1, 0, 0), vector(100, 0, 0)}, RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    active[0] = true;
    active[1] = true;
    active[2] = false;
    if (run_mode == RunMode::gpu)
    {
        quantities.copy_quantity_to_gpu(Quantity::particle_positions);
        quantities.copy_quantity_to_gpu(Quantity::particle_velocities);
        quantities.copy_quantity_to_gpu(Quantity::particle_is_active);
    }
}

void copy_back(QuantitiesManager &quantities, RunMode run_mode)
{
    if (run_mode == RunMode::gpu)
    {
        quantities.copy_quantity_to_cpu(Quantity::particle_positions);
        quantities.copy_quantity_to_cpu(Quantity::particle_velocities);
        quantities.copy_quantity_to_cpu(Quantity::particle_is_active);
    }
}

// The falling column in a domain whose floor is at y = 0.965: in 0.1 s the particles fall about
// 0.05 m, so the lowest of the layers at y = 1.01, 1.02, ... 1.09 (to about 0.960) leaves the
// domain, and the next one (to about 0.970) stays
ParticlesPlaygroundConfiguration falling_column_in_domain(RunMode run_mode)
{
    ParticlesPlaygroundConfiguration configuration = falling_column(run_mode);
    PlaygroundSmartBoxDefinition domain;
    domain.set_name("domain");
    domain.set_box_bounds(vector(-1, 0.965, -1), vector(1, 2, 1));
    configuration.add_box_region(domain);
    configuration.set_domain_name("domain");
    return configuration;
}

RunMode run_mode_to_test()
{
    const RunMode run_mode = GENERATE(RunMode::cpu, RunMode::gpu);
    if (run_mode == RunMode::gpu && !has_gpu())
    {
        SKIP("no CUDA device");
    }
    return run_mode;
}
} // namespace

// --- vector math ----------------------------------------------------------------------

TEST_CASE("dot_product and norm of math_operations.h, as in the original")
{
    CHECK(dot_product(vector(1, 2, 3), vector(4, -5, 6)) == Approx(4.0 - 10.0 + 18.0));
    CHECK(dot_product(vector(3, 4, 0)) == Approx(25.0));
    CHECK(norm(vector(3, 4, 0)) == Approx(5.0));
    CHECK(norm(vector(0, -9.81, 0)) == Approx(9.81));
    CHECK(norm(vector(0, 0, 0)) == 0.0);
}

// --- the steps ----------------------------------------------------------------------

TEST_CASE("the steps update velocities with gravity, then positions, on the CPU and the GPU")
{
    const RunMode run_mode = run_mode_to_test();
    QuantitiesManager quantities;
    three_particles(quantities, run_mode);
    void **data_bag = quantities.get_data_bag(run_mode);

    launch_update_velocities_with_gravity_step(data_bag, run_mode, 3, 0.5, vector(0, -10, 0));
    launch_update_positions_step(data_bag, run_mode, 3, 0.5);
    const Real speed = launch_maximum_speed(data_bag, run_mode, 3);

    copy_back(quantities, run_mode);
    const Real3 *velocities =
        quantities.get_quantity<Real3>(Quantity::particle_velocities, RunMode::cpu);
    const Real3 *positions =
        quantities.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    CHECK(velocities[0].y == Approx(-5.0)); // 0 + (-10 x 0.5)
    CHECK(velocities[1].x == Approx(1.0));
    CHECK(positions[0].y == Approx(-2.5)); // with the new velocity: -5 x 0.5
    CHECK(positions[1].x == Approx(1.5));
    CHECK(positions[1].y == Approx(-0.5));
    // the removed particle does not move, and its speed (100 m/s) is not the largest one
    CHECK(velocities[2].x == Approx(100.0));
    CHECK(velocities[2].y == 0.0);
    CHECK(positions[2].x == Approx(5.0));
    CHECK(speed == Approx(std::sqrt(1.0 + 25.0)));
}

TEST_CASE("particles outside the domain are removed, on the CPU and the GPU")
{
    const RunMode run_mode = run_mode_to_test();
    QuantitiesManager quantities;
    quantities.set_scope_size(QuantityScope::particle_data, 6);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_positions,
                                                    std::vector<Real3>{
                                                        vector(0.5, 0.5, 0.5),
                                                        vector(1, 0.5, 0.5),
                                                        vector(1.01, 0.5, 0.5),
                                                        vector(0.5, -0.01, 0.5),
                                                        vector(0.5, 0.5, 2),
                                                        vector(0.5, 0.5, 0.5),
                                                    },
                                                    RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    std::fill_n(active, 5, true);
    active[5] = false; // removed before: stays removed, even inside
    if (run_mode == RunMode::gpu)
    {
        quantities.copy_quantity_to_gpu(Quantity::particle_positions);
        quantities.copy_quantity_to_gpu(Quantity::particle_is_active);
    }

    launch_deactivate_particles_outside_domain_step(quantities.get_data_bag(run_mode), run_mode, 6,
                                                    vector(0, 0, 0), vector(1, 1, 1));
    if (run_mode == RunMode::gpu)
    {
        quantities.copy_quantity_to_cpu(Quantity::particle_is_active);
    }
    active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    CHECK(active[0]);  // inside
    CHECK(active[1]);  // on a face: inside
    CHECK(!active[2]); // beyond x
    CHECK(!active[3]); // below y
    CHECK(!active[4]); // beyond z
    CHECK(!active[5]);
}

// --- the simulation -----------------------------------------------------------------

TEST_CASE("a simulation falls under gravity and writes an output at every output interval")
{
    const RunMode run_mode = run_mode_to_test();
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(run_mode), "fall");
    const std::size_t particles = solver.get_number_of_particles();
    REQUIRE(particles == 729);
    const Real start_y = solver.get_quantities()
                             .get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu)[0]
                             .y;

    const SimulationSummary summary = solver.start_simulation();
    CHECK(!summary.stopped);
    CHECK(summary.final_time == Approx(0.1));
    CHECK(summary.outputs_written == 5);
    CHECK(summary.number_of_steps >= 5);

    // timeset.h5: exactly the multiples of the output interval
    PlaygroundIOManager reader;
    reader.set_project_folder(solver.get_io_manager().get_project_folder(), IOMode::read);
    const std::vector<Real> times = reader.read_timeset();
    REQUIRE(times.size() == 6);
    for (std::size_t index = 0; index < times.size(); ++index)
    {
        CHECK(times[index] == Approx(0.02 * static_cast<Real>(index)).margin(1e-12));
    }

    // The last output: every particle has v = g t exactly, and fell about g t^2 / 2 (the
    // semi-implicit Euler scheme is off by at most g t dt)
    QuantitiesManager last;
    reader.read_output(5, last);
    REQUIRE(last.get_scope_size(QuantityScope::particle_data) == particles);
    const Real3 *velocities = last.get_quantity<Real3>(Quantity::particle_velocities, RunMode::cpu);
    const Real3 *positions = last.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    const Real t = 0.1;
    const Real g = 9.81;
    const Real largest_timestep = 0.05 * std::sqrt(0.013 / g); // the acceleration criterion
    CHECK(velocities[0].y == Approx(-g * t));
    CHECK(velocities[particles - 1].x == Approx(0.0).margin(1e-12));
    CHECK(positions[0].y == Approx(start_y - (g * t * t / 2)).margin(g * t * largest_timestep));
    CHECK(positions[0].y < start_y - (g * t * t / 2)); // the scheme falls a little faster
}

TEST_CASE("the initialization makes every particle active")
{
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column_in_domain(RunMode::cpu), "active_at_start");
    PlaygroundIOManager reader;
    reader.set_project_folder(solver.get_io_manager().get_project_folder(), IOMode::read);
    QuantitiesManager first;
    reader.read_output(0, first);
    REQUIRE(first.is_enabled(Quantity::particle_is_active));
    const bool *active = first.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    const std::size_t particles = first.get_scope_size(QuantityScope::particle_data);
    CHECK(std::count(active, active + particles, true) == static_cast<std::ptrdiff_t>(particles));
}

TEST_CASE("particles that leave the domain are removed and stop moving")
{
    const RunMode run_mode = run_mode_to_test();
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column_in_domain(run_mode),
               run_mode == RunMode::cpu ? "leave_cpu" : "leave_gpu");
    (void)solver.start_simulation();

    PlaygroundIOManager reader;
    reader.set_project_folder(solver.get_io_manager().get_project_folder(), IOMode::read);
    QuantitiesManager last;
    reader.read_output(5, last);
    const std::size_t particles = last.get_scope_size(QuantityScope::particle_data);
    const bool *active = last.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    const Real3 *positions = last.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    const Real3 *velocities = last.get_quantity<Real3>(Quantity::particle_velocities, RunMode::cpu);
    const auto removed = static_cast<std::size_t>(std::count(active, active + particles, false));
    CHECK(removed == 81); // the lowest of the 9 layers of 9 x 9
    for (std::size_t index = 0; index < particles; ++index)
    {
        if (active[index])
        {
            CHECK(positions[index].y >= 0.965);
            CHECK(velocities[index].y == Approx(-9.81 * 0.1));
        }
        else
        {
            CHECK(positions[index].y < 0.965); // where it left the domain
            CHECK(positions[index].y > 0.95);
            CHECK(velocities[index].y > -9.81 * 0.1); // it stopped falling faster
        }
    }
}

TEST_CASE("every output has the number of neighbors of each particle, from the search")
{
    const RunMode run_mode = run_mode_to_test();
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(run_mode),
               run_mode == RunMode::cpu ? "neighbors_cpu" : "neighbors_gpu");
    (void)solver.start_simulation();

    PlaygroundIOManager reader;
    reader.set_project_folder(solver.get_io_manager().get_project_folder(), IOMode::read);
    // The lattice of 9 x 9 x 9 particles 0.01 m apart, smoothing length 1.3 x 0.01 m
    // (Wendland, reach 2.6 spacings): the center particle has 80 neighbors, a corner 19
    // (i^2 + j^2 + k^2 <= 6 with i, j, k >= 0, not all 0: 3 + 3 + 1 + 3 + 6 + 3). It falls as a
    // block, so it stays so in every output.
    const std::size_t center = 4 + (9 * 4) + (81 * 4);
    for (const int output : {0, 5})
    {
        QuantitiesManager read;
        reader.read_output(output, read);
        REQUIRE(read.is_enabled(Quantity::number_of_neighbors));
        const auto *numbers =
            read.get_quantity<std::int32_t>(Quantity::number_of_neighbors, RunMode::cpu);
        CHECK(numbers[center] == 80);
        CHECK(numbers[0] == 19);
        // the arrays of the search stay in memory, not in the files
        CHECK(!read.is_enabled(Quantity::particle_neighbors));
        CHECK(!read.is_enabled(Quantity::grid_cell_particle_counts));
    }
}

TEST_CASE("every output has the density of each particle, from its neighbors")
{
    const RunMode run_mode = run_mode_to_test();
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(run_mode),
               run_mode == RunMode::cpu ? "density_cpu" : "density_gpu");
    (void)solver.start_simulation();

    PlaygroundIOManager reader;
    reader.set_project_folder(solver.get_io_manager().get_project_folder(), IOMode::read);
    // Water (1000 kg/m3) in a lattice of 9 x 9 x 9 particles of 0.01 m (mass 1 g), smoothing
    // length 1.3 x 0.01 m, Wendland: the center has the lattice sum of the kernel, 1009.5 kg/m3,
    // a corner about a quarter of it. The block falls as one, so every output has the same.
    const std::size_t center = 4 + (9 * 4) + (81 * 4);
    for (const int output : {0, 5})
    {
        QuantitiesManager read;
        reader.read_output(output, read);
        REQUIRE(read.is_enabled(Quantity::particle_calculated_densities));
        const Real *densities =
            read.get_quantity<Real>(Quantity::particle_calculated_densities, RunMode::cpu);
        CHECK(densities[center] == Approx(1009.5).epsilon(1e-4));
        CHECK(densities[0] < 0.5 * densities[center]);
        CHECK(densities[0] > 0.1 * densities[center]);
        // the kernel sum stays in memory, not in the files
        CHECK(!read.is_enabled(Quantity::sph_kernel_sum));
    }
}

TEST_CASE("the CPU and the GPU give the same simulation")
{
    if (!has_gpu())
    {
        SKIP("no CUDA device");
    }
    ParticlesPlaygroundSolver on_cpu;
    initialize(on_cpu, falling_column(RunMode::cpu), "same_cpu");
    (void)on_cpu.start_simulation();
    ParticlesPlaygroundSolver on_gpu;
    initialize(on_gpu, falling_column(RunMode::gpu), "same_gpu");
    (void)on_gpu.start_simulation();

    const Real3 *cpu =
        on_cpu.get_quantities().get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    const Real3 *gpu =
        on_gpu.get_quantities().get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    for (std::size_t index = 0; index < on_cpu.get_number_of_particles(); index += 100)
    {
        CHECK(gpu[index].y == Approx(cpu[index].y).epsilon(1e-12));
    }
    CHECK(on_gpu.get_timeset() == on_cpu.get_timeset());
    const auto *cpu_neighbors = on_cpu.get_quantities().get_quantity<std::int32_t>(
        Quantity::number_of_neighbors, RunMode::cpu);
    const auto *gpu_neighbors = on_gpu.get_quantities().get_quantity<std::int32_t>(
        Quantity::number_of_neighbors, RunMode::cpu);
    CHECK(
        std::equal(cpu_neighbors, cpu_neighbors + on_cpu.get_number_of_particles(), gpu_neighbors));
    const Real *cpu_densities = on_cpu.get_quantities().get_quantity<Real>(
        Quantity::particle_calculated_densities, RunMode::cpu);
    const Real *gpu_densities = on_gpu.get_quantities().get_quantity<Real>(
        Quantity::particle_calculated_densities, RunMode::cpu);
    for (std::size_t index = 0; index < on_cpu.get_number_of_particles(); ++index)
    {
        CHECK(gpu_densities[index] == Approx(cpu_densities[index]).epsilon(1e-9));
    }
}

TEST_CASE("the progress callback sees each output and can stop the simulation")
{
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(RunMode::cpu), "stop");
    std::vector<int> seen;
    const SimulationSummary summary = solver.start_simulation(
        [&seen](const SimulationProgress &progress)
        {
            seen.push_back(progress.output_index);
            CHECK(progress.simulation_time == Approx(0.1));
            return progress.output_index < 2; // stop after output 2
        });
    CHECK(seen == std::vector<int>{1, 2});
    CHECK(summary.stopped);
    CHECK(summary.final_time == Approx(0.04));
    CHECK(solver.get_io_manager().read_timeset().size() == 3);
}

TEST_CASE("a simulation needs the files of the initialization")
{
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(falling_column(RunMode::cpu));
    CHECK_THROWS_AS(solver.start_simulation(), std::logic_error); // no project folder
    solver.set_project_folder(scratch_folder("not_initialized") / "project");
    CHECK_THROWS_WITH(solver.start_simulation(),
                      ContainsSubstring("press Initialize Simulation first"));
}

TEST_CASE("a second run starts again from output 0")
{
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(RunMode::cpu), "again");
    (void)solver.start_simulation();
    const SimulationSummary second = solver.start_simulation();
    CHECK(second.outputs_written == 5);
    CHECK(solver.get_io_manager().read_timeset().size() == 6);
}

TEST_CASE("a missing quantity stops the simulation at its start, not at its first output")
{
    ParticlesPlaygroundSolver solver;
    initialize(solver, falling_column(RunMode::cpu), "missing_quantity");
    // an output of time zero without the particle groups: only the neighbor search needs them
    solver.get_quantities().disable_quantity(Quantity::particle_group_ids);
    solver.get_io_manager().write_output(solver.get_quantities(), 0);

    int outputs = 0;
    CHECK_THROWS_AS(solver.start_simulation(
                        [&outputs](const SimulationProgress &)
                        {
                            ++outputs;
                            return true;
                        }),
                    std::logic_error);
    CHECK(outputs == 0);
    CHECK(!solver.is_initialized());
    CHECK(!std::filesystem::exists(solver.get_io_manager().get_output_path(1)));
}
