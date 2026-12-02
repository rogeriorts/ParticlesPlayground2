#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <postprocessor/box_geometry.h>
#include <postprocessor/particles_playground_post_processor.h>
#include <string>
#include <vector>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkPNGReader.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkProp.h>
#include <vtkPropCollection.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkUnsignedCharArray.h>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace fs = std::filesystem;
using Catch::Approx;
using nlohmann::json;

namespace
{
json real3_json(double x, double y, double z)
{
    json j;
    j["x"] = x;
    j["y"] = y;
    j["z"] = z;
    return j;
}

json box_json(const std::string &name, const Real3 &lower, const Real3 &upper)
{
    json box;
    box["name"] = name;
    box["lower_limit"] = real3_json(lower.x, lower.y, lower.z);
    box["upper_limit"] = real3_json(upper.x, upper.y, upper.z);
    return box;
}

// Writes a configuration file with the given boxes and returns its path.
fs::path write_configuration_file(const std::string &test_name, const std::vector<json> &boxes)
{
    const fs::path test_dir = fs::temp_directory_path() / ("ppg2_" + test_name);
    fs::remove_all(test_dir);
    fs::create_directories(test_dir);

    json configuration;
    configuration["project_name"] = test_name;
    configuration["box_regions"] = boxes;

    const fs::path json_path = test_dir / "configuration.json";
    std::ofstream out_file(json_path);
    out_file << configuration.dump(4);
    return json_path;
}

// Corner number `corner` (0 to 7) of a box: bit 0 picks x, bit 1 picks y, bit 2 picks z
// (0 = lower bound, 1 = upper bound). This is the numbering box_geometry.h documents.
std::array<double, 3> corner_point(const Real3 &lower, const Real3 &upper, unsigned int corner)
{
    return {
        ((corner & 1U) != 0) ? upper.x : lower.x,
        ((corner & 2U) != 0) ? upper.y : lower.y,
        ((corner & 4U) != 0) ? upper.z : lower.z,
    };
}

PlaygroundSmartBoxDefinition make_box(const Real3 &lower, const Real3 &upper)
{
    PlaygroundSmartBoxDefinition box;
    box.set_box_bounds(lower, upper);
    return box;
}

// Number of axes along which the bounds have (almost) no extent.
int flat_axes(const std::array<double, 6> &bounds)
{
    int count = 0;
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        if (bounds.at((2 * axis) + 1) - bounds.at(2 * axis) < 1e-12)
        {
            ++count;
        }
    }
    return count;
}

// The vtkActor objects of the scene (faces, edges, ruler ticks, highlight), in the order they
// were added. Text labels are not vtkActor, so they are left out.
std::vector<vtkActor *> actors_of(vtkRenderer *renderer)
{
    std::vector<vtkActor *> actors;
    vtkPropCollection *props = renderer->GetViewProps();
    props->InitTraversal();
    while (vtkProp *prop = props->GetNextProp())
    {
        if (auto *actor = vtkActor::SafeDownCast(prop))
        {
            actors.push_back(actor);
        }
    }
    return actors;
}

// True if the point is inside the camera view frustum.
bool is_in_view(vtkCamera *camera, double aspect, const std::array<double, 3> &point,
                const std::array<double, 3> &inside_reference)
{
    std::array<double, 24> planes{};
    camera->GetFrustumPlanes(aspect, planes.data());

    // Each plane is (a, b, c, d). Without relying on the direction of the normals, a point is
    // inside when it is on the same side of every plane as a point known to be inside.
    for (std::size_t plane = 0; plane < 6; ++plane)
    {
        const auto value = [&planes, plane](const std::array<double, 3> &p)
        {
            return (planes.at(4 * plane) * p.at(0)) + (planes.at((4 * plane) + 1) * p.at(1)) +
                   (planes.at((4 * plane) + 2) * p.at(2)) + planes.at((4 * plane) + 3);
        };
        if (value(point) * value(inside_reference) < 0.0)
        {
            return false;
        }
    }
    return true;
}
} // namespace

TEST_CASE("box geometry has the right points, faces and edges")
{
    const std::vector<PlaygroundSmartBoxDefinition> boxes = {
        make_box({0, 0, 0}, {1, 2, 3}),
        make_box({-1, -1, -1}, {1, 1, 1}),
    };

    const BoxGeometry geometry = make_box_geometry(boxes);

    // 8 points, 6 faces and 12 edges per box
    CHECK(geometry.faces->GetNumberOfPoints() == 16);
    CHECK(geometry.faces->GetNumberOfPolys() == 12);
    CHECK(geometry.edges->GetNumberOfLines() == 24);
    // Faces and edges share the same points (no copy)
    CHECK(geometry.faces->GetPoints() == geometry.edges->GetPoints());

    SECTION("every corner is where it should be")
    {
        for (vtkIdType box = 0; box < 2; ++box)
        {
            const Real3 lower = boxes.at(static_cast<std::size_t>(box)).get_box_lower_bounds();
            const Real3 upper = boxes.at(static_cast<std::size_t>(box)).get_box_upper_bounds();
            for (unsigned int corner = 0; corner < 8; ++corner)
            {
                std::array<double, 3> point{};
                geometry.faces->GetPoint((box * box_corners_per_box) + corner, point.data());
                const auto expected = corner_point(lower, upper, corner);
                CHECK(point.at(0) == Approx(expected.at(0)));
                CHECK(point.at(1) == Approx(expected.at(1)));
                CHECK(point.at(2) == Approx(expected.at(2)));
            }
        }
    }

    SECTION("every face is a flat quad lying on the box")
    {
        for (vtkIdType cell = 0; cell < geometry.faces->GetNumberOfCells(); ++cell)
        {
            CHECK(geometry.faces->GetCellType(cell) == VTK_QUAD);
            std::array<double, 6> bounds{};
            geometry.faces->GetCellBounds(cell, bounds.data());
            CHECK(flat_axes(bounds) == 1);
        }
    }

    SECTION("every edge is a straight line along one axis, 4 per axis for each box")
    {
        std::array<int, 3> edges_along_axis{0, 0, 0};
        for (vtkIdType cell = 0; cell < geometry.edges->GetNumberOfCells(); ++cell)
        {
            std::array<double, 6> bounds{};
            geometry.edges->GetCellBounds(cell, bounds.data());
            REQUIRE(flat_axes(bounds) == 2);
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                if (bounds.at((2 * axis) + 1) - bounds.at(2 * axis) > 1e-12)
                {
                    ++edges_along_axis.at(axis);
                }
            }
        }
        CHECK(edges_along_axis == std::array<int, 3>{8, 8, 8});
    }

    SECTION("each face has a color, and each box has its own")
    {
        auto *colors =
            vtkUnsignedCharArray::SafeDownCast(geometry.faces->GetCellData()->GetScalars());
        REQUIRE(colors != nullptr);
        CHECK(colors->GetNumberOfComponents() == 3);
        CHECK(colors->GetNumberOfTuples() == 12);
        // all 6 faces of a box share one color; the two boxes differ
        for (vtkIdType face = 1; face < 6; ++face)
        {
            for (int component = 0; component < 3; ++component)
            {
                CHECK(colors->GetComponent(face, component) == colors->GetComponent(0, component));
            }
        }
        bool differ = false;
        for (int component = 0; component < 3; ++component)
        {
            differ =
                differ || colors->GetComponent(0, component) != colors->GetComponent(6, component);
        }
        CHECK(differ);
    }
}

TEST_CASE("box geometry of no boxes is empty")
{
    const BoxGeometry geometry = make_box_geometry({});
    CHECK(geometry.faces->GetNumberOfPoints() == 0);
    CHECK(geometry.faces->GetNumberOfCells() == 0);
    CHECK(geometry.edges->GetNumberOfCells() == 0);
}

TEST_CASE("scene has transparent faces and black 3 pixel edges")
{
    const fs::path json_path =
        write_configuration_file("scene_style", {
                                                    box_json("a", {0, 0, 0}, {1, 1, 1}),
                                                    box_json("b", {2, 0, 0}, {3, 1, 1}),
                                                    box_json("c", {0, 2, 0}, {1, 3, 1}),
                                                });

    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.read_configuration_file(json_path);

    CHECK(post_processor.get_solver().get_box_regions().size() == 3);

    // Two actors however many boxes there are: one for all the faces, one for all the edges
    const auto actors = actors_of(post_processor.get_renderer());
    REQUIRE(actors.size() == 2);

    vtkActor *faces = nullptr;
    vtkActor *edges = nullptr;
    for (vtkActor *actor : actors)
    {
        if (actor->GetProperty()->GetOpacity() < 1.0)
        {
            faces = actor;
        }
        else
        {
            edges = actor;
        }
    }
    REQUIRE(faces != nullptr);
    REQUIRE(edges != nullptr);

    // Faces: transparent
    CHECK(faces->GetProperty()->GetOpacity() ==
          Approx(ParticlesPlaygroundPostProcessor::face_opacity));
    CHECK(faces->GetProperty()->GetOpacity() < 1.0);

    // Edges: opaque, black, 3 pixels wide
    std::array<double, 3> color{};
    edges->GetProperty()->GetColor(color.data());
    CHECK(color == std::array<double, 3>{0.0, 0.0, 0.0});
    CHECK(edges->GetProperty()->GetOpacity() == Approx(1.0));
    CHECK(edges->GetProperty()->GetLineWidth() == Approx(3.0));

    // Several transparent boxes need depth peeling to be drawn correctly
    CHECK(post_processor.get_renderer()->GetUseDepthPeeling() == 1);

    // The scene covers exactly the boxes
    std::array<double, 6> bounds{};
    post_processor.get_renderer()->ComputeVisiblePropBounds(bounds.data());
    CHECK(bounds == std::array<double, 6>{0, 3, 0, 3, 0, 1});
}

TEST_CASE("camera starts with all the boxes in view, seen from an oblique angle")
{
    // Boxes of very different sizes, one far away from the others, with negative coordinates
    const std::vector<PlaygroundSmartBoxDefinition> boxes = {
        make_box({-5, -5, -5}, {5, 5, 5}),
        make_box({1000, 900, 800}, {1001, 901, 801}),
        make_box({-300, 40, -60}, {-299, 90, -10}),
    };
    const fs::path json_path = write_configuration_file(
        "camera_view",
        {
            box_json("big", boxes.at(0).get_box_lower_bounds(), boxes.at(0).get_box_upper_bounds()),
            box_json("far", boxes.at(1).get_box_lower_bounds(), boxes.at(1).get_box_upper_bounds()),
            box_json("negative", boxes.at(2).get_box_lower_bounds(),
                     boxes.at(2).get_box_upper_bounds()),
        });

    // a wide window and a narrow one
    const auto window_size =
        GENERATE(std::pair<int, int>{1280, 800}, std::pair<int, int>{400, 900});
    INFO("window size " << window_size.first << " x " << window_size.second);

    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.get_render_window()->SetSize(window_size.first, window_size.second);
    post_processor.read_configuration_file(json_path);

    vtkCamera *camera = post_processor.get_renderer()->GetActiveCamera();
    const double aspect = static_cast<double>(window_size.first) / window_size.second;

    // The focal point is in the middle of the scene, so it is inside the view
    std::array<double, 3> inside{};
    camera->GetFocalPoint(inside.data());

    for (const auto &box : boxes)
    {
        const Real3 lower = box.get_box_lower_bounds();
        const Real3 upper = box.get_box_upper_bounds();
        for (unsigned int corner = 0; corner < 8; ++corner)
        {
            CHECK(is_in_view(camera, aspect, corner_point(lower, upper, corner), inside));
        }
    }

    // Not looking straight along an axis: every component of the view direction is significant,
    // so the boxes look 3D and not like flat rectangles.
    std::array<double, 3> direction{};
    camera->GetDirectionOfProjection(direction.data());
    for (const double component : direction)
    {
        CHECK(std::abs(component) > 0.1);
    }
}

TEST_CASE("scene stays empty when there are no boxes, and unchanged when a file is invalid")
{
    ParticlesPlaygroundPostProcessor post_processor;

    SECTION("no boxes")
    {
        post_processor.read_configuration_file(write_configuration_file("scene_empty", {}));
        CHECK(actors_of(post_processor.get_renderer()).empty());
    }

    SECTION("invalid file keeps the previous scene")
    {
        post_processor.read_configuration_file(
            write_configuration_file("scene_valid", {box_json("a", {0, 0, 0}, {1, 1, 1})}));
        REQUIRE(actors_of(post_processor.get_renderer()).size() == 2);

        json no_name = box_json("x", {0, 0, 0}, {1, 1, 1});
        no_name.erase("name");
        const fs::path invalid_path = write_configuration_file("scene_invalid", {no_name});

        CHECK_THROWS_AS(post_processor.read_configuration_file(invalid_path), std::runtime_error);
        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
        CHECK(post_processor.get_solver().get_box_regions().size() == 1);
    }

    SECTION("reading a second file replaces the scene")
    {
        const std::vector<json> two_boxes = {
            box_json("a", {0, 0, 0}, {1, 1, 1}),
            box_json("b", {5, 5, 5}, {6, 6, 6}),
        };
        post_processor.read_configuration_file(write_configuration_file("scene_first", two_boxes));
        post_processor.read_configuration_file(
            write_configuration_file("scene_second", {box_json("c", {0, 0, 0}, {2, 2, 2})}));

        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
        std::array<double, 6> bounds{};
        post_processor.get_renderer()->ComputeVisiblePropBounds(bounds.data());
        CHECK(bounds == std::array<double, 6>{0, 2, 0, 2, 0, 2});
    }
}

TEST_CASE("a rendered screenshot shows black edges, colored faces and the background")
{
    const std::vector<json> two_boxes = {
        box_json("a", {0, 0, 0}, {2, 1, 1}),
        box_json("b", {1, 0.5, 0.5}, {3, 2, 2}),
    };
    const fs::path json_path = write_configuration_file("screenshot", two_boxes);
    const fs::path png_path = json_path.parent_path() / "scene.png";

    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.read_configuration_file(json_path);
    post_processor.save_screenshot(png_path);
    REQUIRE(fs::exists(png_path));

    vtkNew<vtkPNGReader> reader;
    reader->SetFileName(png_path.string().c_str());
    reader->Update();
    vtkImageData *image = reader->GetOutput();
    vtkDataArray *pixels = image->GetPointData()->GetScalars();
    REQUIRE(pixels != nullptr);
    REQUIRE(pixels->GetNumberOfComponents() >= 3);

    std::array<int, 3> size{};
    image->GetDimensions(size.data());
    CHECK(size.at(0) == ParticlesPlaygroundPostProcessor::default_window_width);
    CHECK(size.at(1) == ParticlesPlaygroundPostProcessor::default_window_height);

    int black = 0;
    int colored = 0;
    for (vtkIdType pixel = 0; pixel < pixels->GetNumberOfTuples(); ++pixel)
    {
        const double red = pixels->GetComponent(pixel, 0);
        const double green = pixels->GetComponent(pixel, 1);
        const double blue = pixels->GetComponent(pixel, 2);
        if (red < 30 && green < 30 && blue < 30)
        {
            ++black;
        }
        // a face: clearly more saturated than the gray background
        else if (std::max({red, green, blue}) - std::min({red, green, blue}) > 40)
        {
            ++colored;
        }
    }
    CHECK(black > 500);    // the edges: 3 pixels wide lines
    CHECK(colored > 5000); // the transparent faces

    // The top left corner is background
    CHECK(pixels->GetComponent(0, 0) == Approx(0.94 * 255).margin(3));
    CHECK(pixels->GetComponent(0, 1) == Approx(0.94 * 255).margin(3));
    CHECK(pixels->GetComponent(0, 2) == Approx(0.94 * 255).margin(3));
}

namespace
{
ParticlesPlaygroundConfiguration three_box_configuration()
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("highlight");
    for (int i = 0; i < 3; ++i)
    {
        PlaygroundSmartBoxDefinition box;
        box.set_name("box " + std::to_string(i));
        const auto offset = static_cast<Real>(2 * i);
        box.set_box_bounds({offset, 0, 0}, {offset + 1, 1, 1});
        configuration.add_box_region(box);
    }
    return configuration;
}

vtkActor *highlight_actor_of(vtkRenderer *renderer)
{
    for (vtkActor *actor : actors_of(renderer))
    {
        if (actor->GetProperty()->GetLineWidth() ==
            ParticlesPlaygroundPostProcessor::highlight_line_width)
        {
            return actor;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE("one box can be highlighted with thick colored edges")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_configuration(three_box_configuration());
    REQUIRE(actors_of(post_processor.get_renderer()).size() == 2);

    post_processor.set_highlighted_box(1);
    CHECK(actors_of(post_processor.get_renderer()).size() == 3);
    vtkActor *highlight = highlight_actor_of(post_processor.get_renderer());
    REQUIRE(highlight != nullptr);

    std::array<double, 3> color{};
    highlight->GetProperty()->GetColor(color.data());
    CHECK(color == ParticlesPlaygroundPostProcessor::highlight_color);

    // It covers box 1 only (x from 2 to 3)
    std::array<double, 6> bounds{};
    highlight->GetBounds(bounds.data());
    CHECK(bounds == std::array<double, 6>{2, 3, 0, 1, 0, 1});

    SECTION("clearing it removes the actor")
    {
        post_processor.set_highlighted_box(std::nullopt);
        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
        CHECK(!post_processor.get_highlighted_box().has_value());
    }
    SECTION("an index that is not a box clears it")
    {
        post_processor.set_highlighted_box(3);
        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
        CHECK(!post_processor.get_highlighted_box().has_value());
    }
    SECTION("it stays when the scene is rebuilt, and follows the edited box")
    {
        ParticlesPlaygroundConfiguration edited = three_box_configuration();
        PlaygroundSmartBoxDefinition moved = edited.get_box_regions().at(1);
        moved.set_box_bounds({2, 5, 0}, {3, 6, 1});
        edited.replace_box_region(1, moved);

        post_processor.set_configuration(edited, CameraUpdate::keep);
        REQUIRE(post_processor.get_highlighted_box() == std::optional<std::size_t>{1});
        highlight_actor_of(post_processor.get_renderer())->GetBounds(bounds.data());
        CHECK(bounds == std::array<double, 6>{2, 3, 5, 6, 0, 1});
    }
    SECTION("it goes away when its box is removed")
    {
        ParticlesPlaygroundConfiguration edited = three_box_configuration();
        edited.remove_box_region(2);
        edited.remove_box_region(1);
        post_processor.set_configuration(edited, CameraUpdate::keep);
        CHECK(!post_processor.get_highlighted_box().has_value());
        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
    }
}

TEST_CASE("editing keeps the camera where the user put it, opening a file resets it")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_configuration(three_box_configuration());

    vtkCamera *camera = post_processor.get_renderer()->GetActiveCamera();
    camera->Azimuth(70.0); // the user rotates the view
    std::array<double, 3> user_position{};
    camera->GetPosition(user_position.data());

    ParticlesPlaygroundConfiguration edited = three_box_configuration();
    edited.remove_box_region(0);

    std::array<double, 3> position{};
    SECTION("keep")
    {
        post_processor.set_configuration(edited, CameraUpdate::keep);
        camera->GetPosition(position.data());
        CHECK(position == user_position);
    }
    SECTION("reset")
    {
        post_processor.set_configuration(edited, CameraUpdate::reset);
        camera->GetPosition(position.data());
        CHECK(position != user_position);
    }
}

TEST_CASE("the post processor can draw into a render window it does not own")
{
    auto const window = vtkSmartPointer<vtkRenderWindow>::New();
    window->SetSize(300, 200);

    ParticlesPlaygroundPostProcessor const post_processor(window);
    CHECK(post_processor.get_render_window() == window.Get());
    CHECK(post_processor.get_renderer()->GetRenderWindow() == window.Get());
    CHECK(window->GetRenderers()->GetNumberOfItems() == 1);
}
