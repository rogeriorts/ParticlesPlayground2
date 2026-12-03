#include <array>
#include <postprocessor/particles_playground_post_processor.h>
#include <vtkActor.h>
#include <vtkActor2DCollection.h>
#include <vtkDataArray.h>
#include <vtkGlyph3DMapper.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkTextProperty.h>
#include <cmath>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

namespace
{
Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

// Two particles in a quantities manager (as read back from an output file)
void two_particles(QuantitiesManager &quantities)
{
    quantities.set_scope_size(QuantityScope::particle_data, 2);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions, std::vector<Real3>{vector(0, 0, 0), vector(0.1, 0, 0)},
        RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_sizes,
                                                    std::vector<Real>{0.01, 0.02}, RunMode::cpu);
}

bool is_in_scene(const ParticlesPlaygroundPostProcessor &post_processor, vtkActor *actor)
{
    return actor != nullptr &&
           post_processor.get_renderer()->GetActors()->IsItemPresent(actor) != 0;
}
} // namespace

TEST_CASE("particles are drawn as spheres of their size with one glyph mapper")
{
    ParticlesPlaygroundPostProcessor post_processor;
    CHECK(post_processor.get_particles_actor() == nullptr);

    {
        QuantitiesManager quantities;
        two_particles(quantities);
        post_processor.set_particles(quantities);
    } // the post processor keeps its own copy
    CHECK(post_processor.get_particle_count() == 2);
    vtkActor *actor = post_processor.get_particles_actor();
    REQUIRE(actor != nullptr);
    CHECK(is_in_scene(post_processor, actor));

    // The VTK way: one vtkGlyph3DMapper copies a sphere at every point, scaled by its diameter
    auto *mapper = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
    REQUIRE(mapper != nullptr);
    CHECK(mapper->GetScaling());
    CHECK(mapper->GetScaleMode() == vtkGlyph3DMapper::SCALE_BY_MAGNITUDE);
    auto *points = vtkPolyData::SafeDownCast(mapper->GetInputDataObject(0, 0));
    REQUIRE(points != nullptr);
    CHECK(points->GetNumberOfPoints() == 2);
    vtkDataArray *diameters = points->GetPointData()->GetArray("diameter");
    REQUIRE(diameters != nullptr);
    CHECK(diameters->GetTuple1(1) == Approx(0.02));
    std::array<double, 3> point{};
    points->GetPoint(1, point.data());
    CHECK(point[0] == Approx(0.1));
}

TEST_CASE("the opacity of the particles comes from the configuration, also when it changes")
{
    ParticlesPlaygroundPostProcessor post_processor;
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("particles");
    configuration.set_particles_opacity(0.4);
    post_processor.set_configuration(configuration);
    QuantitiesManager quantities;
    two_particles(quantities);
    post_processor.set_particles(quantities);
    CHECK(post_processor.get_particles_actor()->GetProperty()->GetOpacity() == Approx(0.4));

    // An edit rebuilds the scene: the particles stay, with the new opacity
    configuration.set_particles_opacity(0.8);
    post_processor.set_configuration(configuration, CameraUpdate::keep);
    CHECK(is_in_scene(post_processor, post_processor.get_particles_actor()));
    CHECK(post_processor.get_particles_actor()->GetProperty()->GetOpacity() == Approx(0.8));
    CHECK(post_processor.get_particles_opacity() == Approx(0.8));
}

TEST_CASE("clearing, or quantities without positions, remove the particles from the scene")
{
    ParticlesPlaygroundPostProcessor post_processor;
    QuantitiesManager quantities;
    two_particles(quantities);
    post_processor.set_particles(quantities);
    REQUIRE(is_in_scene(post_processor, post_processor.get_particles_actor()));

    post_processor.clear_particles();
    CHECK(post_processor.get_particles_actor() == nullptr);
    CHECK(post_processor.get_particle_count() == 0);
    CHECK(post_processor.get_renderer()->GetActors()->GetNumberOfItems() == 0);

    post_processor.set_particles(quantities);
    post_processor.set_particles(QuantitiesManager{});
    CHECK(post_processor.get_particles_actor() == nullptr);
}

TEST_CASE("removed particles (PARTICLE_IS_ACTIVE false) are not shown")
{
    ParticlesPlaygroundPostProcessor post_processor;
    QuantitiesManager quantities;
    quantities.set_scope_size(QuantityScope::particle_data, 3);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions,
        std::vector<Real3>{vector(0, 0, 0), vector(1, 0, 0), vector(2, 0, 0)}, RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_sizes, std::vector<Real>{0.01, 0.02, 0.03}, RunMode::cpu);
    quantities.enable_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    bool *active = quantities.get_quantity<bool>(Quantity::particle_is_active, RunMode::cpu);
    active[0] = true;
    active[1] = false;
    active[2] = true;
    post_processor.set_particles(quantities);

    CHECK(post_processor.get_particle_count() == 2);
    auto *mapper =
        vtkGlyph3DMapper::SafeDownCast(post_processor.get_particles_actor()->GetMapper());
    auto *points = vtkPolyData::SafeDownCast(mapper->GetInputDataObject(0, 0));
    REQUIRE(points->GetNumberOfPoints() == 2);
    std::array<double, 3> point{};
    points->GetPoint(1, point.data()); // the third particle, after the removed one
    CHECK(point[0] == Approx(2.0));
    CHECK(points->GetPointData()->GetArray("diameter")->GetTuple1(1) == Approx(0.03));
    CHECK(points->GetPointData()->GetArray("PARTICLE_SIZES")->GetTuple1(1) == Approx(0.03));

    // every particle removed: nothing is drawn
    active[0] = false;
    active[2] = false;
    post_processor.set_particles(quantities);
    CHECK(post_processor.get_particles_actor() == nullptr);
    CHECK(post_processor.get_particle_count() == 0);
}

TEST_CASE("particles without sizes get the default diameter")
{
    ParticlesPlaygroundPostProcessor post_processor;
    QuantitiesManager quantities;
    quantities.set_scope_size(QuantityScope::particle_data, 1);
    quantities.enable_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    post_processor.set_particles(quantities);
    auto *mapper =
        vtkGlyph3DMapper::SafeDownCast(post_processor.get_particles_actor()->GetMapper());
    auto *points = vtkPolyData::SafeDownCast(mapper->GetInputDataObject(0, 0));
    CHECK(points->GetPointData()->GetArray("diameter")->GetTuple1(0) ==
          Approx(ParticlesPlaygroundPostProcessor::default_particle_diameter));
}

namespace
{
// Two particles with positions (3, 4, 0) and (0, 0, -2) and group ids 1 and 5
void colored_particles(QuantitiesManager &quantities)
{
    quantities.set_scope_size(QuantityScope::particle_data, 2);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions, std::vector<Real3>{vector(3, 4, 0), vector(0, 0, -2)},
        RunMode::cpu);
    quantities.enable_quantity_and_copy_from_source(Quantity::particle_group_ids,
                                                    std::vector<std::int16_t>{1, 5}, RunMode::cpu);
}

// The post processor showing those particles, colored by `coloring`
void show_colored(ParticlesPlaygroundPostProcessor &post_processor,
                  const ParticleColoring &coloring)
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("colors");
    configuration.set_particles_coloring(coloring);
    post_processor.set_configuration(configuration);
    QuantitiesManager quantities;
    colored_particles(quantities);
    post_processor.set_particles(quantities);
}

// The value that colors each particle, from the "color" point array
std::vector<double> color_values(const ParticlesPlaygroundPostProcessor &post_processor)
{
    auto *mapper =
        vtkGlyph3DMapper::SafeDownCast(post_processor.get_particles_actor()->GetMapper());
    auto *points = vtkPolyData::SafeDownCast(mapper->GetInputDataObject(0, 0));
    vtkDataArray *colors =
        points->GetPointData()->GetArray(ParticlesPlaygroundPostProcessor::color_array_name);
    std::vector<double> values;
    for (vtkIdType id = 0; colors != nullptr && id < colors->GetNumberOfTuples(); ++id)
    {
        values.push_back(colors->GetTuple1(id));
    }
    return values;
}

bool scalars_shown(const ParticlesPlaygroundPostProcessor &post_processor)
{
    return post_processor.get_particles_actor()->GetMapper()->GetScalarVisibility() != 0;
}
} // namespace

TEST_CASE("particles are colored by the magnitude of a vector quantity, with a color bar")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_colored(post_processor, {Quantity::particle_positions, ColorComponent::magnitude});
    CHECK(scalars_shown(post_processor));
    CHECK(color_values(post_processor) == std::vector<double>{5.0, 2.0}); // |(3,4,0)|, |(0,0,-2)|

    vtkScalarBarActor *bar = post_processor.get_color_bar();
    REQUIRE(bar != nullptr);
    REQUIRE(post_processor.get_color_bar_title() != nullptr);
    CHECK(std::string(post_processor.get_color_bar_title()->GetInput()) ==
          "PARTICLE_POSITIONS Magnitude");
    CHECK(post_processor.get_renderer()->GetActors2D()->IsItemPresent(bar) != 0);
    // bottom left corner, with the range of the values
    CHECK(bar->GetPosition()[0] < 0.1);
    CHECK(bar->GetPosition()[1] < 0.1);
    const double *range = bar->GetLookupTable()->GetRange();
    CHECK(range[0] == Approx(2.0));
    CHECK(range[1] == Approx(5.0));
}

TEST_CASE("particles are colored by one component of a vector quantity")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_colored(post_processor, {Quantity::particle_positions, ColorComponent::z});
    CHECK(color_values(post_processor) == std::vector<double>{0.0, -2.0});
    CHECK(std::string(post_processor.get_color_bar_title()->GetInput()) ==
          "PARTICLE_POSITIONS (z)");
}

TEST_CASE("particles are colored by a scalar quantity")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_colored(post_processor, {Quantity::particle_group_ids, ColorComponent::magnitude});
    CHECK(color_values(post_processor) == std::vector<double>{1.0, 5.0});
    CHECK(std::string(post_processor.get_color_bar_title()->GetInput()) == "PARTICLE_GROUP_IDS");
}

TEST_CASE("solid color, or a quantity the particles do not have, has no color bar")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_colored(post_processor, {});
    CHECK(!scalars_shown(post_processor));
    CHECK(post_processor.get_color_bar() == nullptr);

    // these particles have no sizes
    show_colored(post_processor, {Quantity::particle_sizes, ColorComponent::magnitude});
    CHECK(!scalars_shown(post_processor));
    CHECK(post_processor.get_color_bar() == nullptr);
    CHECK(post_processor.get_color_bar_title() == nullptr);
}

TEST_CASE("changing the coloring in the configuration recolors the particles at once")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_colored(post_processor, {Quantity::particle_positions, ColorComponent::x});
    CHECK(color_values(post_processor) == std::vector<double>{3.0, 0.0});

    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("colors");
    configuration.set_particles_coloring({Quantity::particle_positions, ColorComponent::y});
    post_processor.set_configuration(configuration, CameraUpdate::keep);
    CHECK(color_values(post_processor) == std::vector<double>{4.0, 0.0});
    CHECK(std::string(post_processor.get_color_bar_title()->GetInput()) ==
          "PARTICLE_POSITIONS (y)");
    CHECK(post_processor.get_renderer()->GetActors2D()->GetNumberOfItems() == 2); // one bar
                                                                                  // and its label

    post_processor.clear_particles();
    CHECK(post_processor.get_color_bar() == nullptr);
    CHECK(post_processor.get_renderer()->GetActors2D()->GetNumberOfItems() == 0);
}
