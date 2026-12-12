#include <array>
#include <cmath>
#include <filesystem>
#include <postprocessor/particles_playground_post_processor.h>
#include <string>
#include <vtkMapper.h>
#include <vtkProperty.h>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Approx;
namespace fs = std::filesystem;

namespace
{
GeometryDefinition geometry(const std::string &name, const std::string &file)
{
    GeometryDefinition definition;
    definition.set_name(name);
    definition.set_file(file);
    return definition;
}

// The open box (open_box.stl of the test data) and a file that is not there
ParticlesPlaygroundConfiguration configuration_with_geometries()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("geometries");
    configuration.add_geometry(geometry("open box", "open_box.stl"));
    configuration.add_geometry(geometry("lost", "lost.stl"));
    return configuration;
}

fs::path data_folder()
{
    return {PPG_TEST_DATA_DIR};
}
} // namespace

TEST_CASE("the geometries are drawn as surfaces with the edges of their triangles")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_geometry_folder(data_folder());
    post_processor.set_configuration(configuration_with_geometries());

    const auto &views = post_processor.get_geometries();
    REQUIRE(views.size() == 2);
    CHECK(views[0].triangles.size() == 10);
    CHECK(views[0].error.empty());
    // a file that cannot be read does not stop the others
    CHECK(views[1].triangles.empty());
    CHECK_THAT(views[1].error, Catch::Matchers::ContainsSubstring("could not open it"));

    REQUIRE(post_processor.get_geometry_actors().size() == 1);
    vtkActor *actor = post_processor.get_geometry_actors().front().Get();
    CHECK(actor->GetProperty()->GetEdgeVisibility() != 0);
    CHECK(actor->GetProperty()->GetOpacity() == ParticlesPlaygroundPostProcessor::geometry_opacity);
    const double *bounds = actor->GetBounds();
    CHECK(bounds[0] == Approx(-0.01));
    CHECK(bounds[1] == Approx(0.99));
    CHECK(bounds[3] == Approx(1.0));
}

TEST_CASE("the highlighted geometries have their edges in the highlight color")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_geometry_folder(data_folder());
    post_processor.set_configuration(configuration_with_geometries());
    const auto edge_red = [&post_processor]
    {
        std::array<double, 3> color{};
        post_processor.get_geometry_actors().front()->GetProperty()->GetEdgeColor(color.data());
        return color[0];
    };
    CHECK(edge_red() == 0.0);
    post_processor.set_highlighted_geometries({0, 7});
    CHECK(edge_red() == ParticlesPlaygroundPostProcessor::highlight_color[0]);
    post_processor.set_highlighted_geometries({});
    CHECK(edge_red() == 0.0);
}

TEST_CASE("without geometries the view has no geometry actor")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_geometry_folder(data_folder());
    post_processor.set_configuration(configuration_with_geometries());
    ParticlesPlaygroundConfiguration empty;
    empty.set_project_name("empty");
    post_processor.set_configuration(empty);
    CHECK(post_processor.get_geometries().empty());
    CHECK(post_processor.get_geometry_actors().empty());
}

TEST_CASE("the view shows the triangles of the simulation, subdivided to the maximum edge size")
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("refined");
    GeometryDefinition box = geometry("open box", "open_box.stl");
    box.set_maximum_edge_size(1.0); // cuts the diagonal of each face
    configuration.add_geometry(box);
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_geometry_folder(data_folder());
    post_processor.set_configuration(configuration);

    const GeometryView &view = post_processor.get_geometries().front();
    CHECK(view.original_count == 10);
    CHECK(view.original_maximum_edge == Approx(std::sqrt(2.0)));
    CHECK(view.triangles.size() == 20);
    CHECK(post_processor.get_geometry_actors().front()->GetMapper()->GetInput() != nullptr);

    // a size changed afterwards is used, and one larger than the file is not
    box.set_maximum_edge_size(3.0);
    configuration.replace_geometry(0, box);
    post_processor.set_configuration(configuration);
    CHECK(post_processor.get_geometries().front().triangles.size() == 10);
    CHECK(!post_processor.get_geometries().front().warning.empty());
}
