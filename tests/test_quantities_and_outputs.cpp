#include <H5Cpp.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <solver/io_manager.h>
#include <solver/particles_playground_solver.h>
#include <solver/quantities_manager.h>
#include <stdexcept>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace fs = std::filesystem;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
// An empty folder of this test in the temporary folder
fs::path scratch_folder(const std::string &name)
{
    const fs::path folder = fs::temp_directory_path() / "ppg2_quantities_and_outputs" / name;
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

// Three particles in a quantities manager, as the initialization leaves them
void fill_three_particles(QuantitiesManager &quantities)
{
    quantities.set_scope_size(QuantityScope::particle_data, 3);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_positions,
                                                    std::vector<Real3>{
                                                        vector(0.1, 0.2, 0.3),
                                                        vector(-1.5, 2.25, 1e-9),
                                                        vector(1.0 / 3.0, 0, 7),
                                                    },
                                                    RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_sizes, std::vector<Real>{0.01, 0.02, 0.005}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_group_ids, std::vector<std::int16_t>{0, 4, 2}, RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    active[0] = true;
    active[1] = false;
    active[2] = true;
}

PlaygroundSmartBoxDefinition box(const std::string &name, Real3 lower, Real3 upper)
{
    PlaygroundSmartBoxDefinition definition;
    definition.set_name(name);
    definition.set_box_bounds(lower, upper);
    return definition;
}

// A tank, a column of 0.1 m filled with particles of 0.01 m (9 x 9 x 9 = 729) and a block of
// 0.2 m with particles of 0.05 m (3 x 3 x 3 = 27)
ParticlesPlaygroundConfiguration two_sources()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("two sources");
    configuration.add_box_region(box("tank", vector(0, 0, 0), vector(1, 1, 1)));
    configuration.add_box_region(box("column", vector(0, 0, 0), vector(0.1, 0.1, 0.1)));
    configuration.add_box_region(box("block", vector(0.5, 0.5, 0.5), vector(0.7, 0.7, 0.7)));
    MaterialDefinition water(MaterialType::fluid);
    water.set_name("water");
    water.set_density(1000);
    water.set_viscosity(0.001);
    configuration.add_material(water);
    ParticleGroupDefinition fine;
    fine.set_name("fine");
    fine.set_size(0.01);
    fine.set_kernel_factor(1.3);
    fine.set_material("water");
    ParticleGroupDefinition coarse = fine;
    coarse.set_name("coarse");
    coarse.set_size(0.05);
    configuration.add_particle_group(fine);
    configuration.add_particle_group(coarse);
    VolumetricSource column;
    column.set_name("column");
    column.set_box_region("column");
    column.set_particle_group("fine");
    VolumetricSource block = column;
    block.set_name("block");
    block.set_box_region("block");
    block.set_particle_group("coarse");
    configuration.add_volumetric_source(column);
    configuration.add_volumetric_source(block);
    return configuration;
}
} // namespace

// --- quantities -----------------------------------------------------------------------

TEST_CASE("the quantities have the names, scopes and types of the original")
{
    CHECK(name_of(QuantityScope::particle_data) == "PARTICLE_DATA");
    CHECK(name_of(Quantity::particle_positions) == "PARTICLE_POSITIONS");
    CHECK(name_of(Quantity::particle_sizes) == "PARTICLE_SIZES");
    CHECK(name_of(Quantity::particle_group_ids) == "PARTICLE_GROUP_IDS");
    CHECK(name_of(Quantity::particle_velocities) == "PARTICLE_VELOCITIES");
    CHECK(info_of(Quantity::particle_positions).data_type == QuantityDataType::real3);
    CHECK(info_of(Quantity::particle_group_ids).data_type == QuantityDataType::int16);
    CHECK(name_of(Quantity::particle_is_active) == "PARTICLE_IS_ACTIVE");
    CHECK(info_of(Quantity::particle_is_active).data_type == QuantityDataType::boolean);
    CHECK(size_of(QuantityDataType::boolean) == 1);
    CHECK(name_of(Quantity::number_of_neighbors) == "NUMBER_OF_NEIGHBORS");
    CHECK(info_of(Quantity::number_of_neighbors).data_type == QuantityDataType::int32);
    CHECK(name_of(Quantity::sph_kernel_sum) == "SPH_KERNEL_SUM");
    CHECK(name_of(Quantity::particle_calculated_densities) == "PARTICLE_CALCULATED_DENSITIES");
    CHECK(info_of(Quantity::particle_group_masses).scope == QuantityScope::particle_group_data);
    CHECK(name_of(Quantity::triangles) == "TRIANGLES");
    CHECK(info_of(Quantity::triangles).data_type == QuantityDataType::int3);
    CHECK(info_of(Quantity::triangles).scope == QuantityScope::triangle_data);
    CHECK(name_of(Quantity::vertex_coordinates) == "VERTEX_COORDINATES");
    CHECK(info_of(Quantity::vertex_coordinates).scope == QuantityScope::vertex_data);
    CHECK(name_of(QuantityScope::triangle_data) == "TRIANGLE_DATA");
    CHECK(name_of(QuantityScope::vertex_data) == "VERTEX_DATA");
    // Saved on disk: the quantities of the particles that describe them, the triangles of the
    // geometries and their vertices. The arrays of the
    // neighbor search (the grid, the list of pairs, ...) and the kernel sum stay in memory.
    std::vector<std::string> saved;
    for (const QuantityInfo &info : quantity_table)
    {
        if (info.saved_on_disk)
        {
            CHECK((info.scope == QuantityScope::particle_data ||
                   info.scope == QuantityScope::triangle_data ||
                   info.scope == QuantityScope::vertex_data));
            saved.emplace_back(info.name);
        }
    }
    CHECK(saved == std::vector<std::string>{
                       "PARTICLE_POSITIONS", "PARTICLE_SIZES", "PARTICLE_GROUP_IDS",
                       "PARTICLE_VELOCITIES", "PARTICLE_IS_ACTIVE", "NUMBER_OF_NEIGHBORS",
                       "PARTICLE_CALCULATED_DENSITIES", "TRIANGLES", "VERTEX_COORDINATES"});
    CHECK(info_of(Quantity::particle_neighbors).scope == QuantityScope::particle_neighbors_data);
    CHECK(name_of(QuantityScope::grid_data) == "GRID_DATA");
}

TEST_CASE("a quantity is enabled with a copy of its helper array, of the size of its scope")
{
    QuantitiesManager quantities;
    fill_three_particles(quantities);
    CHECK(quantities.is_enabled(Quantity::particle_positions));
    CHECK(quantities.get_scope_size(QuantityScope::particle_data) == 3);
    CHECK(quantities.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu)[1].y ==
          Approx(2.25));
    CHECK(quantities.get_quantity<std::int16_t>(Quantity::particle_group_ids, RunMode::cpu)[1] ==
          4);

    // The data bag of the kernels finds it by index_of(quantity)
    void **bag = quantities.get_data_bag(RunMode::cpu);
    CHECK(bag[index_of(Quantity::particle_sizes)] ==
          quantities.get_quantity<Real>(Quantity::particle_sizes, RunMode::cpu));

    // Wrong type, wrong size, twice
    QuantitiesManager other;
    other.set_scope_size(QuantityScope::particle_data, 2);
    CHECK_THROWS_AS(other.enable_quantity<Real>(Quantity::particle_positions, RunMode::cpu),
                    std::logic_error);
    CHECK_THROWS_AS(other.enable_quantity_and_copy_from_source(
                        Quantity::particle_sizes, std::vector<Real>{1, 2, 3}, RunMode::cpu),
                    std::logic_error);
    other.enable_quantity<Real>(Quantity::particle_sizes, RunMode::cpu);
    CHECK_THROWS_AS(other.enable_quantity<Real>(Quantity::particle_sizes, RunMode::cpu),
                    std::logic_error);

    quantities.reset();
    CHECK(!quantities.is_enabled(Quantity::particle_positions));
    CHECK(quantities.get_scope_size(QuantityScope::particle_data) == 0);
}

// --- outputs and timeset ------------------------------------------------------------

TEST_CASE("an output written by the io manager is read back exactly")
{
    PlaygroundIOManager io;
    io.set_project_folder(scratch_folder("round_trip") / "project", IOMode::write);
    CHECK(fs::is_directory(io.get_outputs_folder())); // created
    CHECK(io.get_output_path(0).filename() == "output0.h5");
    CHECK(io.get_timeset_path().filename() == "timeset.h5");

    QuantitiesManager written;
    fill_three_particles(written);
    io.write_output(written, 0);

    QuantitiesManager read;
    io.read_output(0, read);
    REQUIRE(read.get_scope_size(QuantityScope::particle_data) == 3);
    for (const QuantityInfo &info : quantity_table)
    {
        CHECK(read.is_enabled(info.quantity) == written.is_enabled(info.quantity));
    }
    const Real3 *positions = read.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    const Real3 *original = written.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    for (std::size_t index = 0; index < 3; ++index)
    {
        // exact: the doubles go to the file and back unchanged
        CHECK(positions[index].x == original[index].x);
        CHECK(positions[index].y == original[index].y);
        CHECK(positions[index].z == original[index].z);
        CHECK(read.get_quantity<Real>(Quantity::particle_sizes, RunMode::cpu)[index] ==
              written.get_quantity<Real>(Quantity::particle_sizes, RunMode::cpu)[index]);
        CHECK(
            read.get_quantity<std::int16_t>(Quantity::particle_group_ids, RunMode::cpu)[index] ==
            written.get_quantity<std::int16_t>(Quantity::particle_group_ids, RunMode::cpu)[index]);
        CHECK(read.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu)[index] ==
              written.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu)[index]);
    }
}

TEST_CASE("the output file has the layout of the original: a group per scope, a dataset per "
          "quantity")
{
    PlaygroundIOManager io;
    io.set_project_folder(scratch_folder("layout"), IOMode::write);
    QuantitiesManager quantities;
    fill_three_particles(quantities);
    io.write_output(quantities, 0);

    const H5::H5File file(io.get_output_path(0).string(), H5F_ACC_RDONLY);
    REQUIRE(file.nameExists("PARTICLE_DATA"));
    const H5::Group group = file.openGroup("PARTICLE_DATA");
    for (const char *name : {"PARTICLE_POSITIONS", "PARTICLE_SIZES", "PARTICLE_GROUP_IDS"})
    {
        REQUIRE(group.nameExists(name));
        hsize_t length = 0;
        group.openDataSet(name).getSpace().getSimpleExtentDims(&length);
        CHECK(length == 3);
    }
    const H5::CompType position_type = group.openDataSet("PARTICLE_POSITIONS").getCompType();
    REQUIRE(position_type.getNmembers() == 3);
    CHECK(position_type.getMemberName(0) == "x");
    CHECK(position_type.getMemberName(2) == "z");
    CHECK(group.openDataSet("PARTICLE_GROUP_IDS").getIntType().getSize() == 2); // 16 bits
    // PARTICLE_IS_ACTIVE: HDF5 has no bool, so one byte, 0 or 1
    REQUIRE(group.nameExists("PARTICLE_IS_ACTIVE"));
    const H5::DataSet active = group.openDataSet("PARTICLE_IS_ACTIVE");
    CHECK(active.getIntType().getSize() == 1);
    std::vector<std::int8_t> bytes(3);
    active.read(bytes.data(), H5::PredType::NATIVE_INT8);
    CHECK(bytes == std::vector<std::int8_t>{1, 0, 1});
}

TEST_CASE("PARTICLE_IS_ACTIVE written by another program as other integers is read as bool")
{
    PlaygroundIOManager io;
    io.set_project_folder(scratch_folder("other_booleans"), IOMode::write);
    {
        const H5::H5File file(io.get_output_path(0).string(), H5F_ACC_TRUNC);
        const H5::Group group = file.createGroup("PARTICLE_DATA");
        const std::array<hsize_t, 1> length{4};
        const H5::DataSpace space(1, length.data());
        const std::array<Real3, 4> positions{
            vector(0, 0, 0),
            vector(1, 0, 0),
            vector(2, 0, 0),
            vector(3, 0, 0),
        };
        H5::CompType const position_type(sizeof(Real3));
        position_type.insertMember("x", HOFFSET(Real3, x), H5::PredType::NATIVE_DOUBLE);
        position_type.insertMember("y", HOFFSET(Real3, y), H5::PredType::NATIVE_DOUBLE);
        position_type.insertMember("z", HOFFSET(Real3, z), H5::PredType::NATIVE_DOUBLE);
        group.createDataSet("PARTICLE_POSITIONS", position_type, space)
            .write(positions.data(), position_type);
        const std::array<std::int32_t, 4> flags{0, 7, -1, 1000}; // 32 bits, not only 0 and 1
        group.createDataSet("PARTICLE_IS_ACTIVE", H5::PredType::NATIVE_INT32, space)
            .write(flags.data(), H5::PredType::NATIVE_INT32);
    }
    QuantitiesManager read;
    io.read_output(0, read);
    const bool *active = read.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    CHECK(!active[0]);
    CHECK(active[1]);
    CHECK(active[2]);
    CHECK(active[3]);
}

TEST_CASE("only the enabled quantities are written")
{
    PlaygroundIOManager io;
    io.set_project_folder(scratch_folder("partial"), IOMode::write);
    QuantitiesManager quantities;
    quantities.set_scope_size(QuantityScope::particle_data, 2);
    quantities.enable_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    io.write_output(quantities, 3);

    QuantitiesManager read;
    io.read_output(3, read);
    CHECK(read.get_scope_size(QuantityScope::particle_data) == 2);
    CHECK(read.is_enabled(Quantity::particle_positions));
    CHECK(!read.is_enabled(Quantity::particle_sizes));
}

TEST_CASE("the timeset maps each output index to its time")
{
    PlaygroundIOManager io;
    io.set_project_folder(scratch_folder("timeset"), IOMode::write);
    io.write_timeset({0.0, 0.01, 0.02});
    const std::vector<Real> times = io.read_timeset();
    REQUIRE(times.size() == 3);
    CHECK(times[1] == 0.01);

    {
        const H5::H5File file(io.get_timeset_path().string(), H5F_ACC_RDONLY);
        CHECK(file.nameExists("timeset"));
    } // closed before it is written again

    io.write_timeset({0.0}); // replaced, not appended
    CHECK(io.read_timeset().size() == 1);
}

TEST_CASE("files that are missing or wrong are refused, with the reason")
{
    const fs::path folder = scratch_folder("bad");
    PlaygroundIOManager io;
    io.set_project_folder(folder, IOMode::write);
    QuantitiesManager quantities;
    SECTION("no output file")
    {
        CHECK_THROWS_WITH(io.read_output(7, quantities), ContainsSubstring("does not exist"));
    }
    SECTION("no timeset")
    {
        CHECK_THROWS_WITH((void)io.read_timeset(), ContainsSubstring("does not exist"));
    }
    SECTION("not an HDF5 file")
    {
        std::ofstream(io.get_output_path(0)) << "not hdf5";
        CHECK_THROWS_WITH(io.read_output(0, quantities),
                          ContainsSubstring("cannot read the output file"));
    }
    SECTION("no particle positions")
    {
        {
            const H5::H5File file(io.get_output_path(0).string(), H5F_ACC_TRUNC);
            file.createGroup("PARTICLE_DATA");
        }
        CHECK_THROWS_WITH(io.read_output(0, quantities),
                          ContainsSubstring("PARTICLE_DATA/PARTICLE_POSITIONS is missing"));
    }
    SECTION("reading a project folder that does not exist")
    {
        PlaygroundIOManager reader;
        CHECK_THROWS_WITH(reader.set_project_folder(folder / "nothing", IOMode::read),
                          ContainsSubstring("does not exist"));
    }
}

// --- the initialization -------------------------------------------------------------

TEST_CASE("initializing fills the quantities from the sources and writes the output of time 0")
{
    const fs::path project = scratch_folder("initialize") / "two sources";
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(two_sources());
    CHECK_THROWS_AS(solver.initialize(), std::logic_error); // no project folder yet
    solver.set_project_folder(project);

    solver.initialize();
    CHECK(solver.is_initialized());
    REQUIRE(solver.get_number_of_particles() == 729 + 27);
    const QuantitiesManager &quantities = solver.get_quantities();
    const auto *groups =
        quantities.get_quantity<std::int16_t>(Quantity::particle_group_ids, RunMode::cpu);
    CHECK(groups[0] == 0);   // the sources in order: the column first
    CHECK(groups[755] == 1); // then the block
    CHECK(quantities.get_quantity<Real>(Quantity::particle_sizes, RunMode::cpu)[755] ==
          Approx(0.05));
    CHECK(solver.get_timeset() == std::vector<Real>{0.0});

    // On disk: output0.h5 and timeset.h5 = { 0 }
    PlaygroundIOManager reader;
    reader.set_project_folder(project, IOMode::read);
    CHECK(reader.read_timeset() == std::vector<Real>{0.0});
    QuantitiesManager read;
    reader.read_output(0, read);
    CHECK(read.get_scope_size(QuantityScope::particle_data) == 756);
    CHECK(read.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu)[0].x ==
          quantities.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu)[0].x);
}

TEST_CASE("every output is written by the same routine, which extends the timeset")
{
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(two_sources());
    solver.set_project_folder(scratch_folder("outputs") / "project");
    solver.initialize();

    CHECK(solver.write_output(0.01) == 1);
    CHECK(solver.write_output(0.02) == 2);
    CHECK(solver.get_timeset() == std::vector<Real>{0.0, 0.01, 0.02});
    CHECK(fs::exists(solver.get_io_manager().get_output_path(2)));
    CHECK(solver.get_io_manager().read_timeset().size() == 3);

    // A new initialization starts the timeset again
    solver.initialize();
    CHECK(solver.get_io_manager().read_timeset() == std::vector<Real>{0.0});
}

TEST_CASE("a new configuration removes the quantities of the initialization")
{
    ParticlesPlaygroundSolver solver;
    solver.set_configuration(two_sources());
    solver.set_project_folder(scratch_folder("reset") / "project");
    solver.initialize();
    solver.set_configuration(two_sources());
    CHECK(!solver.is_initialized());
    CHECK(solver.get_number_of_particles() == 0);
    CHECK(!solver.get_quantities().is_enabled(Quantity::particle_positions));
    CHECK(solver.get_timeset().empty());
}
