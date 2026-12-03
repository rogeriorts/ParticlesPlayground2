#include <array>
#include <postprocessor/particles_playground_post_processor.h>
#include <vtkActor.h>
#include <vtkDataArray.h>
#include <vtkGlyph3DMapper.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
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
