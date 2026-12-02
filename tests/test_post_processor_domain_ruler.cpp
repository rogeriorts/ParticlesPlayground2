#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <postprocessor/box_geometry.h>
#include <postprocessor/particles_playground_post_processor.h>
#include <postprocessor/ruler_geometry.h>
#include <string>
#include <vector>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkIdList.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProp.h>
#include <vtkPropCollection.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace fs = std::filesystem;
using Catch::Approx;

namespace
{
PlaygroundSmartBoxDefinition limits_box(const std::string &name, Real3 lower, Real3 upper)
{
    PlaygroundSmartBoxDefinition box;
    box.set_name(name);
    box.set_box_bounds(lower, upper);
    return box;
}

// A tank from (0, 0, 0) to (4, 2, 1) that is the domain, and two small boxes inside it.
ParticlesPlaygroundConfiguration tank_configuration(int ruler_divisions)
{
    ParticlesPlaygroundConfiguration configuration;
    configuration.set_project_name("ruler");
    configuration.add_box_region(limits_box("tank", {0, 0, 0}, {4, 2, 1}));
    configuration.add_box_region(limits_box("water", {0, 0, 0}, {1, 1, 1}));
    configuration.add_box_region(limits_box("obstacle", {2, 0, 0.25}, {2.5, 0.5, 0.75}));
    configuration.set_domain_name("tank");
    configuration.set_domain_ruler_divisions(ruler_divisions);
    return configuration;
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

std::vector<vtkBillboardTextActor3D *> texts_of(vtkRenderer *renderer)
{
    std::vector<vtkBillboardTextActor3D *> texts;
    vtkPropCollection *props = renderer->GetViewProps();
    props->InitTraversal();
    while (vtkProp *prop = props->GetNextProp())
    {
        if (auto *text = vtkBillboardTextActor3D::SafeDownCast(prop))
        {
            texts.push_back(text);
        }
    }
    return texts;
}

std::array<double, 3> point_of(vtkPolyData *data, vtkIdType id)
{
    std::array<double, 3> point{};
    data->GetPoint(id, point.data());
    return point;
}
} // namespace

// --- ruler geometry (no window needed) --------------------------------------------------

TEST_CASE("ruler labels show the coordinate without rounding noise")
{
    CHECK(ruler_label_text(0.8000000000000002, 0.164) == "0.8");
    CHECK(ruler_label_text(1e-17, 0.1) == "0");
    CHECK(ruler_label_text(-1e-17, 0.1) == "0");
    CHECK(ruler_label_text(-0.02, 0.164) == "-0.02");
    CHECK(ruler_label_text(1.62, 0.164) == "1.62");
    CHECK(ruler_label_text(1234.5, 100.0) == "1234.5");
}

TEST_CASE("the ruler has a tick and a label at every division of the three lower edges")
{
    const PlaygroundSmartBoxDefinition tank = limits_box("tank", {0, 0, 0}, {4, 2, 1});
    const RulerGeometry ruler = make_ruler_geometry(tank, 4);
    const double tick = ruler_tick_fraction * 4.0; // largest dimension is 4

    // 5 ticks per axis (4 divisions), each tick a two-point line
    REQUIRE(ruler.ticks->GetNumberOfLines() == 15);
    REQUIRE(ruler.ticks->GetNumberOfPoints() == 30);
    REQUIRE(ruler.tick_labels.size() == 15);
    REQUIRE(ruler.axis_titles.size() == 3);

    SECTION("the labels are the coordinates, x then y then z, from lower to upper")
    {
        const std::vector<std::string> expected{
            "0", "1",    "2",   "3",    "4", // x: 0 to 4
            "0", "0.5",  "1",   "1.5",  "2", // y: 0 to 2
            "0", "0.25", "0.5", "0.75", "1", // z: 0 to 1
        };
        for (std::size_t i = 0; i < expected.size(); ++i)
        {
            INFO("label " << i);
            CHECK(ruler.tick_labels.at(i).text == expected.at(i));
        }
    }
    SECTION("ticks start on the edges through the lower corner and point away from the box")
    {
        for (vtkIdType tick_number = 0; tick_number < 15; ++tick_number)
        {
            INFO("tick " << tick_number);
            const auto axis = static_cast<std::size_t>(tick_number / 5);
            const double coordinate = static_cast<double>(tick_number % 5) *
                                      std::array<double, 3>{1.0, 0.5, 0.25}.at(axis);
            const std::array<double, 3> base = point_of(ruler.ticks, 2 * tick_number);
            const std::array<double, 3> end = point_of(ruler.ticks, (2 * tick_number) + 1);

            // the base is on the axis, at the coordinate of the tick; the other two are 0
            for (std::size_t c = 0; c < 3; ++c)
            {
                CHECK(base.at(c) == Approx(c == axis ? coordinate : 0.0).margin(1e-12));
            }
            // the tick has the tick length and leaves the box (a coordinate goes below 0)
            const double length =
                std::hypot(end.at(0) - base.at(0), end.at(1) - base.at(1), end.at(2) - base.at(2));
            CHECK(length == Approx(tick));
            CHECK(std::min({end.at(0), end.at(1), end.at(2)}) < 0.0);
            CHECK(end.at(axis) == Approx(base.at(axis))); // perpendicular to its axis
        }
    }
    SECTION("x labels are below their ticks, y and z labels on their left")
    {
        CHECK(ruler.tick_labels.at(0).anchor == LabelAnchor::below);
        CHECK(ruler.tick_labels.at(5).anchor == LabelAnchor::left);
        CHECK(ruler.tick_labels.at(10).anchor == LabelAnchor::left);
        CHECK(ruler.tick_labels.at(0).position.at(1) < 0.0); // under the x axis
        CHECK(ruler.tick_labels.at(5).position.at(0) < 0.0); // left of the y axis
    }
    SECTION("the labels at the lower corner, where the three axes meet, are not on each other")
    {
        const auto &x0 = ruler.tick_labels.at(0).position;
        const auto &y0 = ruler.tick_labels.at(5).position;
        const auto &z0 = ruler.tick_labels.at(10).position;
        CHECK(x0 != y0);
        CHECK(y0 != z0);
        CHECK(x0 != z0);
    }
    SECTION("each axis has its title just past its upper end")
    {
        CHECK(ruler.axis_titles.at(0).text == "x");
        CHECK(ruler.axis_titles.at(1).text == "y");
        CHECK(ruler.axis_titles.at(2).text == "z");
        CHECK(ruler.axis_titles.at(0).position.at(0) > 4.0);
        CHECK(ruler.axis_titles.at(1).position.at(1) > 2.0);
        CHECK(ruler.axis_titles.at(2).position.at(2) > 1.0);
    }
}

TEST_CASE("the last tick is exactly at the upper limit, even with awkward numbers")
{
    const PlaygroundSmartBoxDefinition tank =
        limits_box("tank", {-0.02, -0.02, -0.02}, {1.62, 0.82, 0.42});
    const RulerGeometry ruler = make_ruler_geometry(tank, 10);
    CHECK(ruler.tick_labels.at(0).text == "-0.02");
    CHECK(ruler.tick_labels.at(10).text == "1.62");
    CHECK(ruler.tick_labels.at(5).text == "0.8");
    CHECK(point_of(ruler.ticks, 20).at(0) == 1.62);
}

TEST_CASE("a ruler needs a box with a size and at least one division")
{
    CHECK_THROWS_AS(make_ruler_geometry(limits_box("tank", {0, 0, 0}, {1, 1, 1}), 0),
                    std::invalid_argument);
    CHECK_THROWS_AS(make_ruler_geometry(PlaygroundSmartBoxDefinition{}, 4), std::invalid_argument);
}

// --- keeping the labels readable -----------------------------------------------------------

TEST_CASE("a label's rectangle on the screen follows its anchor")
{
    const ScreenRectangle below = label_rectangle(100, 50, 20, 10, LabelAnchor::below);
    CHECK(below.left == 90);
    CHECK(below.right == 110);
    CHECK(below.bottom == 40);
    CHECK(below.top == 50);

    const ScreenRectangle left = label_rectangle(100, 50, 20, 10, LabelAnchor::left);
    CHECK(left.left == 80);
    CHECK(left.right == 100);
    CHECK(left.bottom == 45);
    CHECK(left.top == 55);

    const ScreenRectangle centered = label_rectangle(100, 50, 20, 10, LabelAnchor::centered);
    CHECK(centered.left == 90);
    CHECK(centered.top == 55);
}

TEST_CASE("labels that would cover a more important label are hidden")
{
    const std::vector<ScreenRectangle> rectangles{
        {0, 10, 0, 10},  // kept: first
        {5, 15, 5, 15},  // covers the first: hidden
        {12, 20, 0, 10}, // 2 pixels from the first, padding 4: hidden
        {20, 30, 0, 10}, // far enough from the first; the hidden ones do not count: kept
        {0, 10, 20, 30}, // above the first: kept
    };
    CHECK(keep_labels_apart(rectangles, 4.0) == std::vector<bool>{true, false, false, true, true});
    CHECK(keep_labels_apart({}, 4.0).empty());
}

TEST_CASE("the ends of the axes are the most important labels")
{
    // 2 divisions: 3 ticks per axis, indices x 0-2, y 3-5, z 6-8
    CHECK(ruler_label_priority(2) == std::vector<std::size_t>{0, 2, 3, 5, 6, 8, 1, 4, 7});
    CHECK(ruler_label_priority(1) == std::vector<std::size_t>{0, 1, 2, 3, 4, 5});
}

TEST_CASE("with many divisions, labels are thinned out on the screen but the ticks stay")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.get_render_window()->SetSize(400, 300);
    post_processor.set_configuration(tank_configuration(100));
    const fs::path image = fs::temp_directory_path() / "ppg2_ruler_crowded.png";
    post_processor.save_screenshot(image); // renders a frame

    const auto texts = texts_of(post_processor.get_renderer());
    REQUIRE(texts.size() == 3 + (3 * 101));
    std::size_t visible = 0;
    for (vtkBillboardTextActor3D *text : texts)
    {
        visible += text->GetVisibility() != 0 ? 1 : 0;
    }
    CHECK(visible < 60);
    // the three titles and the upper end of the x axis are always readable
    CHECK(texts.at(0)->GetVisibility() != 0);
    CHECK(texts.at(1)->GetVisibility() != 0);
    CHECK(texts.at(2)->GetVisibility() != 0);
    CHECK(texts.at(4)->GetVisibility() != 0);

    // every tick is still drawn: 3 axes * 101 ticks
    auto *ticks = vtkPolyDataMapper::SafeDownCast(
        actors_of(post_processor.get_renderer()).at(2)->GetMapper());
    REQUIRE(ticks != nullptr);
    CHECK(ticks->GetInput()->GetNumberOfLines() == 303);
    fs::remove(image);
}

// --- the ruler in the scene -----------------------------------------------------------------

TEST_CASE("the domain box gets a ruler in the scene, with one text per label")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_configuration(tank_configuration(5));
    CHECK(post_processor.get_ruler_divisions() == 5);

    // 3 titles + 3 axes * 6 tick labels; the titles come first (most important)
    const auto texts = texts_of(post_processor.get_renderer());
    REQUIRE(texts.size() == 21);
    CHECK(std::string(texts.at(0)->GetInput()) == "x");
    CHECK(std::string(texts.at(3)->GetInput()) == "0"); // then the ends of the x axis: 0 ...
    CHECK(std::string(texts.at(4)->GetInput()) == "4"); // ... and 4

    // box faces, box edges, ruler ticks
    const auto actors = actors_of(post_processor.get_renderer());
    REQUIRE(actors.size() == 3);
    CHECK(actors.at(2)->GetProperty()->GetLineWidth() ==
          ParticlesPlaygroundPostProcessor::ruler_line_width);

    SECTION("changing the divisions changes the ruler")
    {
        post_processor.set_configuration(tank_configuration(2), CameraUpdate::keep);
        CHECK(texts_of(post_processor.get_renderer()).size() == (3 * 3) + 3);
    }
    SECTION("no domain, no ruler")
    {
        ParticlesPlaygroundConfiguration no_domain = tank_configuration(5);
        no_domain.set_domain_name("");
        post_processor.set_configuration(no_domain, CameraUpdate::keep);
        CHECK(texts_of(post_processor.get_renderer()).empty());
        CHECK(actors_of(post_processor.get_renderer()).size() == 2);
    }
}

// --- which boxes are drawn -----------------------------------------------------------------

TEST_CASE("the viewer draws every box; the window draws the domain and the selected box")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_configuration(tank_configuration(4));

    SECTION("all boxes by default")
    {
        CHECK(post_processor.get_box_visibility() == BoxVisibility::all);
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0, 1, 2});
    }

    post_processor.set_box_visibility(BoxVisibility::domain_and_highlighted);

    SECTION("only the domain while nothing is selected")
    {
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0});
        // the drawn faces are the tank only
        std::array<double, 6> bounds{};
        actors_of(post_processor.get_renderer()).at(0)->GetBounds(bounds.data());
        CHECK(bounds == std::array<double, 6>{0, 4, 0, 2, 0, 1});
    }
    SECTION("the selected box appears, and goes away when it is not selected anymore")
    {
        post_processor.set_highlighted_box(2);
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0, 2});
        post_processor.set_highlighted_box(1);
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0, 1});
        post_processor.set_highlighted_box(std::nullopt);
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0});
    }
    SECTION("selecting the domain draws it once")
    {
        post_processor.set_highlighted_box(0);
        CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0});
    }
    SECTION("without a domain and a selection nothing is drawn")
    {
        ParticlesPlaygroundConfiguration no_domain = tank_configuration(4);
        no_domain.set_domain_name("");
        post_processor.set_configuration(no_domain);
        CHECK(post_processor.get_shown_boxes().empty());
        CHECK(actors_of(post_processor.get_renderer()).empty());
    }
    SECTION("a box keeps its color when only some boxes are drawn")
    {
        post_processor.set_highlighted_box(2);
        vtkActor *faces = actors_of(post_processor.get_renderer()).at(0);
        auto *mapper = vtkPolyDataMapper::SafeDownCast(faces->GetMapper());
        REQUIRE(mapper != nullptr);
        vtkDataArray *colors = mapper->GetInput()->GetCellData()->GetScalars();

        const ParticlesPlaygroundConfiguration configuration = tank_configuration(4);
        const BoxGeometry everything = make_box_geometry(configuration.get_box_regions());
        vtkDataArray *all_colors = everything.faces->GetCellData()->GetScalars();
        // shown box number 1 is box 2: its first face must have box 2's color
        for (int c = 0; c < 3; ++c)
        {
            CHECK(colors->GetComponent(box_faces_per_box, c) ==
                  all_colors->GetComponent(2 * box_faces_per_box, c));
        }
    }
}

TEST_CASE("the camera starts with every box in view, also the boxes that are not drawn")
{
    ParticlesPlaygroundConfiguration configuration = tank_configuration(4);
    configuration.add_box_region(limits_box("far away", {20, 0, 0}, {21, 1, 1}));

    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_box_visibility(BoxVisibility::domain_and_highlighted);
    post_processor.set_configuration(configuration);

    // the camera looks at a point between the tank and the far box
    std::array<double, 3> focal_point{};
    post_processor.get_renderer()->GetActiveCamera()->GetFocalPoint(focal_point.data());
    CHECK(focal_point.at(0) > 5.0);
}

// --- the point marker (seed point of the selected volumetric source) -------------------------

TEST_CASE("a point can be marked with a small sphere, kept when the scene is rebuilt")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_configuration(tank_configuration(4));
    const std::size_t without = actors_of(post_processor.get_renderer()).size();

    post_processor.set_marker(Real3{1.0, 0.5, 0.25});
    REQUIRE(actors_of(post_processor.get_renderer()).size() == without + 1);
    vtkActor *marker = actors_of(post_processor.get_renderer()).back();

    // centered on the point, radius = marker_size_fraction * 4 (the largest dimension)
    std::array<double, 6> bounds{};
    marker->GetBounds(bounds.data());
    const double radius = ParticlesPlaygroundPostProcessor::marker_size_fraction * 4.0;
    CHECK((bounds.at(0) + bounds.at(1)) / 2 == Approx(1.0));
    CHECK((bounds.at(2) + bounds.at(3)) / 2 == Approx(0.5));
    CHECK((bounds.at(4) + bounds.at(5)) / 2 == Approx(0.25));
    CHECK(bounds.at(1) - bounds.at(0) == Approx(2 * radius).epsilon(0.01));
    std::array<double, 3> color{};
    marker->GetProperty()->GetColor(color.data());
    CHECK(color == ParticlesPlaygroundPostProcessor::highlight_color);

    SECTION("kept when the scene is rebuilt")
    {
        post_processor.set_configuration(tank_configuration(4), CameraUpdate::keep);
        CHECK(actors_of(post_processor.get_renderer()).size() == without + 1);
        CHECK(post_processor.get_marker().has_value());
    }
    SECTION("cleared")
    {
        post_processor.set_marker(std::nullopt);
        CHECK(actors_of(post_processor.get_renderer()).size() == without);
    }
}

TEST_CASE("several boxes can be highlighted and several points marked at once")
{
    ParticlesPlaygroundPostProcessor post_processor;
    post_processor.set_box_visibility(BoxVisibility::domain_and_highlighted);
    post_processor.set_configuration(tank_configuration(4));

    // the water (box 1) and the obstacle (box 2), an index that is not a box, and box 2 again
    post_processor.set_highlighted_boxes({2, 1, 7, 2});
    CHECK(post_processor.get_highlighted_boxes() == std::vector<std::size_t>{2, 1});
    CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0, 1, 2});

    // one actor for all the highlighted edges, around both boxes
    vtkActor *highlight = nullptr;
    for (vtkActor *actor : actors_of(post_processor.get_renderer()))
    {
        if (actor->GetProperty()->GetLineWidth() ==
            ParticlesPlaygroundPostProcessor::highlight_line_width)
        {
            highlight = actor;
        }
    }
    REQUIRE(highlight != nullptr);
    std::array<double, 6> bounds{};
    highlight->GetBounds(bounds.data());
    CHECK(bounds == std::array<double, 6>{0, 2.5, 0, 1, 0, 1});

    const std::size_t before = actors_of(post_processor.get_renderer()).size();
    post_processor.set_markers({Real3{0.5, 0.5, 0.5}, Real3{2.2, 0.2, 0.5}});
    CHECK(actors_of(post_processor.get_renderer()).size() == before + 2);
    CHECK(post_processor.get_markers().size() == 2);

    post_processor.set_highlighted_boxes({});
    CHECK(post_processor.get_shown_boxes() == std::vector<std::size_t>{0});
}
