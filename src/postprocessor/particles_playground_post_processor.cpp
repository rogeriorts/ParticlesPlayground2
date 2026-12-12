#include <postprocessor/particles_playground_post_processor.h>

#include <postprocessor/box_geometry.h>
#include <postprocessor/ruler_geometry.h>
#include <solver/geometry_import.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCommand.h>
#include <vtkDoubleArray.h>
#include <vtkCoordinate.h>
#include <vtkGlyph3DMapper.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkSphereSource.h>
#include <vtkMath.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkTextRenderer.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkMapper.h>
#include <vtkPNGWriter.h>
#include <vtkUnsignedCharArray.h>
#include <vtkImageData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkWindowToImageFilter.h>

namespace
{
constexpr double background_gray = 0.94;

// Initial viewing direction: the scene is seen from an oblique angle, so the boxes look 3D.
constexpr double initial_azimuth_degrees = 35.0;
constexpr double initial_elevation_degrees = 25.0;

vtkSmartPointer<vtkActor> make_face_actor(vtkPolyData *faces)
{
    auto const mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(faces);
    mapper->SetScalarModeToUseCellData(); // one color per face, stored in the cell data
    mapper->SetColorModeToDirectScalars();
    mapper->ScalarVisibilityOn();
    mapper->StaticOn(); // the data never changes: skip the per frame update checks

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetOpacity(ParticlesPlaygroundPostProcessor::face_opacity);
    return actor;
}

vtkSmartPointer<vtkActor> make_edge_actor(vtkPolyData *edges)
{
    auto const mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(edges);
    mapper->ScalarVisibilityOff();
    mapper->StaticOn();

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    vtkProperty *property = actor->GetProperty();
    property->SetColor(0.0, 0.0, 0.0);
    property->SetLineWidth(ParticlesPlaygroundPostProcessor::edge_line_width);
    property->LightingOff(); // flat black, no shading
    return actor;
}

// A text that always faces the camera and keeps its size on screen when zooming.
vtkSmartPointer<vtkBillboardTextActor3D> make_text_actor(const RulerLabel &label, int font_size,
                                                         bool bold)
{
    auto actor = vtkSmartPointer<vtkBillboardTextActor3D>::New();
    actor->SetInput(label.text.c_str());
    actor->SetPosition(label.position.at(0), label.position.at(1), label.position.at(2));
    vtkTextProperty *text = actor->GetTextProperty();
    text->SetFontSize(font_size);
    text->SetColor(0.0, 0.0, 0.0);
    text->SetBold(bold ? 1 : 0);
    switch (label.anchor)
    {
    case LabelAnchor::below:
        text->SetJustificationToCentered();
        text->SetVerticalJustificationToTop();
        break;
    case LabelAnchor::left:
        text->SetJustificationToRight();
        text->SetVerticalJustificationToCentered();
        break;
    case LabelAnchor::centered:
        text->SetJustificationToCentered();
        text->SetVerticalJustificationToCentered();
        break;
    }
    return actor;
}
} // namespace

ParticlesPlaygroundPostProcessor::ParticlesPlaygroundPostProcessor()
    : ParticlesPlaygroundPostProcessor(vtkSmartPointer<vtkRenderWindow>::New())
{
    render_window->SetSize(default_window_width, default_window_height);
}

ParticlesPlaygroundPostProcessor::ParticlesPlaygroundPostProcessor(
    vtkSmartPointer<vtkRenderWindow> window)
    : renderer(vtkSmartPointer<vtkRenderer>::New()), render_window(std::move(window)),
      label_observer(renderer->AddObserver(vtkCommand::StartEvent, this,
                                           &ParticlesPlaygroundPostProcessor::place_ruler_labels))
{
    // Correct drawing of the transparent faces: depth peeling needs alpha bit planes and no
    // multisampling. FXAA gives smooth edges without multisampling.
    render_window->SetAlphaBitPlanes(1);
    render_window->SetMultiSamples(0);
    renderer->SetUseDepthPeeling(1);
    renderer->SetMaximumNumberOfPeels(50);
    renderer->SetOcclusionRatio(0.1);
    renderer->SetUseFXAA(true);

    renderer->SetBackground(background_gray, background_gray, background_gray);
    render_window->AddRenderer(renderer);

    // Before every frame, choose which ruler labels can be shown without covering each other
}

ParticlesPlaygroundPostProcessor::~ParticlesPlaygroundPostProcessor()
{
    // The renderer may outlive this object (the window of the user interface holds it too)
    renderer->RemoveObserver(label_observer);
}

void ParticlesPlaygroundPostProcessor::read_configuration_file(
    const std::filesystem::path &json_path)
{
    const auto configuration = ParticlesPlaygroundConfiguration::read_file(json_path); // throws
    geometry_folder = json_path.parent_path();
    set_configuration(configuration, CameraUpdate::reset);
}

void ParticlesPlaygroundPostProcessor::set_configuration(
    const ParticlesPlaygroundConfiguration &configuration, CameraUpdate camera)
{
    solver.set_configuration(configuration);
    ruler_divisions = configuration.get_domain_ruler_divisions();
    particles_opacity = configuration.get_particles_opacity();
    particles_coloring = configuration.get_particles_coloring();
    load_geometries(configuration.get_geometries());
    build_scene(camera);
}

bool ParticlesPlaygroundPostProcessor::is_box_shown(std::size_t box_index) const
{
    if (box_visibility == BoxVisibility::all)
    {
        return true;
    }
    const bool is_domain =
        solver.has_domain() &&
        solver.get_box_regions().at(box_index).get_name() == solver.get_domain().get_name();
    return is_domain || std::find(highlighted_boxes.begin(), highlighted_boxes.end(), box_index) !=
                            highlighted_boxes.end();
}

std::vector<std::size_t> ParticlesPlaygroundPostProcessor::get_shown_boxes() const
{
    std::vector<std::size_t> shown;
    for (std::size_t index = 0; index < solver.get_box_regions().size(); ++index)
    {
        if (is_box_shown(index))
        {
            shown.push_back(index);
        }
    }
    return shown;
}

void ParticlesPlaygroundPostProcessor::build_scene(CameraUpdate camera)
{
    renderer->RemoveAllViewProps();
    highlight_actor = nullptr;
    marker_actors.clear();
    geometry_actors.clear();
    ruler_texts.clear();
    if (particles_actor != nullptr)
    {
        particles_actor->GetProperty()->SetOpacity(particles_opacity);
        renderer->AddActor(particles_actor);
    }
    apply_particle_coloring(); // also adds the color bar

    const auto &boxes = solver.get_box_regions();
    // Boxes that do not exist anymore are not highlighted
    highlighted_boxes.erase(std::remove_if(highlighted_boxes.begin(), highlighted_boxes.end(),
                                           [&boxes](std::size_t index)
                                           { return index >= boxes.size(); }),
                            highlighted_boxes.end());
    build_geometries();
    if (boxes.empty())
    {
        if (!geometry_actors.empty() && camera == CameraUpdate::reset)
        {
            reset_camera();
        }
        return;
    }

    // Each box keeps the color of its position in box_regions, whichever boxes are drawn
    const std::vector<std::size_t> shown = get_shown_boxes();
    if (!shown.empty())
    {
        std::vector<PlaygroundSmartBoxDefinition> shown_boxes;
        shown_boxes.reserve(shown.size());
        for (const std::size_t index : shown)
        {
            shown_boxes.push_back(boxes.at(index));
        }
        const BoxGeometry geometry = make_box_geometry(shown_boxes, shown);
        renderer->AddActor(make_face_actor(geometry.faces));
        renderer->AddActor(make_edge_actor(geometry.edges));
    }
    if (solver.has_domain())
    {
        build_ruler();
    }
    build_highlight();
    build_marker();

    if (camera == CameraUpdate::reset)
    {
        reset_camera();
    }
}

void ParticlesPlaygroundPostProcessor::clear_particles()
{
    if (particles_actor != nullptr)
    {
        renderer->RemoveActor(particles_actor);
        particles_actor = nullptr;
    }
    remove_color_bar();
    particles_cloud = nullptr;
    particles_mapper = nullptr;
    particle_count = 0;
}

void ParticlesPlaygroundPostProcessor::set_particles(const QuantitiesManager &quantities)
{
    clear_particles();
    const std::size_t count = quantities.get_scope_size(QuantityScope::particle_data);
    if (count == 0 || !quantities.is_enabled(Quantity::particle_positions) ||
        !quantities.is_on(Quantity::particle_positions, RunMode::cpu))
    {
        return;
    }
    const auto *positions =
        quantities.get_quantity<Real3>(Quantity::particle_positions, RunMode::cpu);
    // Without sizes (a file that does not have them), every sphere gets the same small size
    const bool has_sizes = quantities.is_enabled(Quantity::particle_sizes) &&
                           quantities.is_on(Quantity::particle_sizes, RunMode::cpu);
    const Real *sizes =
        has_sizes ? quantities.get_quantity<Real>(Quantity::particle_sizes, RunMode::cpu) : nullptr;

    // One point per particle, with its diameter. Every particle is shown, also the removed ones
    // (PARTICLE_IS_ACTIVE false: they left the domain); color by PARTICLE_IS_ACTIVE to tell them
    // apart.
    auto const points = vtkSmartPointer<vtkPoints>::New();
    points->SetDataTypeToDouble();
    points->SetNumberOfPoints(static_cast<vtkIdType>(count));
    auto const diameters = vtkSmartPointer<vtkDoubleArray>::New();
    diameters->SetName("diameter");
    diameters->SetNumberOfValues(static_cast<vtkIdType>(count));
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto id = static_cast<vtkIdType>(index);
        const Real3 &position = positions[index];
        points->SetPoint(id, position.x, position.y, position.z);
        diameters->SetValue(id, sizes != nullptr ? sizes[index] : default_particle_diameter);
    }
    particle_count = count;
    auto const cloud = vtkSmartPointer<vtkPolyData>::New();
    cloud->SetPoints(points);
    cloud->GetPointData()->AddArray(diameters);

    // Every quantity saved on disk that the particles have, to color them by it: a point array
    // named after the quantity (3 components for a vector)
    for (const QuantityInfo &info : quantity_table)
    {
        if (info.scope != QuantityScope::particle_data || !info.saved_on_disk ||
            !quantities.is_enabled(info.quantity) || !quantities.is_on(info.quantity, RunMode::cpu))
        {
            continue;
        }
        auto const values = vtkSmartPointer<vtkDoubleArray>::New();
        values->SetName(std::string(info.name).c_str());
        values->SetNumberOfComponents(info.data_type == QuantityDataType::real3 ? 3 : 1);
        values->SetNumberOfTuples(static_cast<vtkIdType>(count));
        for (std::size_t index = 0; index < count; ++index)
        {
            const auto id = static_cast<vtkIdType>(index);
            switch (info.data_type)
            {
            case QuantityDataType::real3:
            {
                const Real3 &value =
                    quantities.get_quantity<Real3>(info.quantity, RunMode::cpu)[index];
                values->SetTuple3(id, value.x, value.y, value.z);
                break;
            }
            case QuantityDataType::real:
                values->SetValue(id,
                                 quantities.get_quantity<Real>(info.quantity, RunMode::cpu)[index]);
                break;
            case QuantityDataType::int16:
                values->SetValue(
                    id, quantities.get_quantity<std::int16_t>(info.quantity, RunMode::cpu)[index]);
                break;
            case QuantityDataType::boolean:
                values->SetValue(
                    id, quantities.get_quantity<bool>(info.quantity, RunMode::cpu)[index] ? 1 : 0);
                break;
            case QuantityDataType::int32:
                values->SetValue(
                    id, quantities.get_quantity<std::int32_t>(info.quantity, RunMode::cpu)[index]);
                break;
            case QuantityDataType::neighbors_pair: // not quantities of the particles
            case QuantityDataType::int3:
                break;
            }
        }
        cloud->GetPointData()->AddArray(values);
    }

    // A sphere of diameter 1, scaled at each point by its diameter
    auto const sphere = vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetRadius(0.5);
    sphere->SetThetaResolution(particle_sphere_theta_resolution);
    sphere->SetPhiResolution(particle_sphere_phi_resolution);
    auto const mapper = vtkSmartPointer<vtkGlyph3DMapper>::New();
    mapper->SetInputData(cloud);
    mapper->SetSourceConnection(sphere->GetOutputPort());
    mapper->SetScaleArray("diameter");
    mapper->SetScaleModeToScaleByMagnitude();
    mapper->ScalingOn();
    mapper->ScalarVisibilityOff();

    particles_actor = vtkSmartPointer<vtkActor>::New();
    particles_actor->SetMapper(mapper);
    particles_actor->GetProperty()->SetColor(particle_color.at(0), particle_color.at(1),
                                             particle_color.at(2));
    particles_actor->GetProperty()->SetOpacity(particles_opacity);
    renderer->AddActor(particles_actor);
    particles_cloud = cloud;
    particles_mapper = mapper;
    apply_particle_coloring();
}

void ParticlesPlaygroundPostProcessor::remove_color_bar()
{
    if (color_bar != nullptr)
    {
        renderer->RemoveActor2D(color_bar);
        color_bar = nullptr;
    }
    if (color_bar_title != nullptr)
    {
        renderer->RemoveActor2D(color_bar_title);
        color_bar_title = nullptr;
    }
}

void ParticlesPlaygroundPostProcessor::apply_particle_coloring()
{
    remove_color_bar();
    if (particles_actor == nullptr || particles_cloud == nullptr || particles_mapper == nullptr)
    {
        return;
    }
    vtkDataArray *source = particles_coloring.quantity.has_value()
                               ? particles_cloud->GetPointData()->GetArray(
                                     std::string(name_of(*particles_coloring.quantity)).c_str())
                               : nullptr;
    if (source == nullptr)
    {
        // One solid color: no quantity chosen, or the particles do not have it
        particles_mapper->ScalarVisibilityOff();
        return;
    }

    // The value of each particle: the quantity, or for a vector its magnitude or one component
    const vtkIdType count = source->GetNumberOfTuples();
    auto const colors = vtkSmartPointer<vtkDoubleArray>::New();
    colors->SetName(color_array_name);
    colors->SetNumberOfValues(count);
    const bool is_vector = source->GetNumberOfComponents() == 3;
    double minimum = 0.0;
    double maximum = 0.0;
    for (vtkIdType id = 0; id < count; ++id)
    {
        double value = 0.0;
        if (!is_vector)
        {
            value = source->GetComponent(id, 0);
        }
        else if (particles_coloring.component == ColorComponent::magnitude)
        {
            Real3 vector;
            vector.x = source->GetComponent(id, 0);
            vector.y = source->GetComponent(id, 1);
            vector.z = source->GetComponent(id, 2);
            value = norm(vector);
        }
        else
        {
            value = source->GetComponent(id, static_cast<int>(particles_coloring.component) -
                                                 1); // x 0, y 1, z 2
        }
        colors->SetValue(id, value);
        minimum = id == 0 ? value : std::min(minimum, value);
        maximum = id == 0 ? value : std::max(maximum, value);
    }
    if (maximum <= minimum) // every particle has the same value: a small range around it
    {
        const double pad = std::max(std::abs(minimum) * 0.01, 1e-12);
        minimum -= pad;
        maximum += pad;
    }
    particles_cloud->GetPointData()->AddArray(colors); // replaces the one of an earlier coloring
    particles_cloud->GetPointData()->SetActiveScalars(color_array_name);

    if (particles_lookup_table == nullptr)
    {
        particles_lookup_table = vtkSmartPointer<vtkLookupTable>::New();
        particles_lookup_table->SetHueRange(color_low_hue, color_high_hue);
    }
    particles_lookup_table->SetTableRange(minimum, maximum);
    particles_lookup_table->Build();
    particles_mapper->SetLookupTable(particles_lookup_table);
    particles_mapper->SetScalarModeToUsePointData();
    particles_mapper->SetColorModeToMapScalars();
    particles_mapper->SetScalarRange(minimum, maximum);
    particles_mapper->ScalarVisibilityOn();
    particles_mapper->Modified();

    // The color bar, horizontal, in the bottom left corner, with its numbers below it. Its
    // label is a text of its own just above it: the title of vtkScalarBarActor shares the box of
    // the numbers and covers them.
    color_bar = vtkSmartPointer<vtkScalarBarActor>::New();
    color_bar->SetLookupTable(particles_lookup_table);
    color_bar->SetOrientationToHorizontal();
    color_bar->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
    color_bar->SetPosition(color_bar_position.at(0), color_bar_position.at(1));
    color_bar->SetWidth(color_bar_size.at(0));
    color_bar->SetHeight(color_bar_size.at(1));
    color_bar->SetNumberOfLabels(5);
    color_bar->SetLabelFormat("%.3g");
    color_bar->SetTextPositionToPrecedeScalarBar(); // horizontal: the numbers below the bar
    color_bar->UnconstrainedFontSizeOn();
    vtkTextProperty *numbers = color_bar->GetLabelTextProperty();
    numbers->SetColor(0.0, 0.0, 0.0);
    numbers->SetFontSize(color_bar_font_size);
    numbers->ShadowOff();
    numbers->ItalicOff();
    numbers->BoldOff();
    renderer->AddActor2D(color_bar);

    color_bar_title = vtkSmartPointer<vtkTextActor>::New();
    color_bar_title->SetInput(coloring_label(particles_coloring).c_str());
    color_bar_title->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
    color_bar_title->SetPosition(color_bar_position.at(0),
                                 color_bar_position.at(1) + color_bar_size.at(1));
    vtkTextProperty *title = color_bar_title->GetTextProperty();
    title->SetColor(0.0, 0.0, 0.0);
    title->SetFontSize(color_bar_font_size + 2);
    title->BoldOn();
    title->ShadowOff();
    title->SetJustificationToLeft();
    title->SetVerticalJustificationToBottom();
    renderer->AddActor2D(color_bar_title);
}

void ParticlesPlaygroundPostProcessor::build_ruler()
{
    const RulerGeometry ruler = make_ruler_geometry(solver.get_domain(), ruler_divisions);

    auto const mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(ruler.ticks);
    mapper->ScalarVisibilityOff();
    mapper->StaticOn();
    auto const ticks = vtkSmartPointer<vtkActor>::New();
    ticks->SetMapper(mapper);
    ticks->GetProperty()->SetColor(0.0, 0.0, 0.0);
    ticks->GetProperty()->SetLineWidth(ruler_line_width);
    ticks->GetProperty()->LightingOff();
    renderer->AddActor(ticks);

    // Most important first: the axis titles, then the labels at the ends of the axes, ...
    for (const RulerLabel &title : ruler.axis_titles)
    {
        add_ruler_text(title, ruler_title_font_size, true);
    }
    for (const std::size_t index : ruler_label_priority(ruler_divisions))
    {
        add_ruler_text(ruler.tick_labels.at(index), ruler_label_font_size, false);
    }
}

void ParticlesPlaygroundPostProcessor::add_ruler_text(const RulerLabel &label, int font_size,
                                                      bool bold)
{
    RulerText text;
    text.actor = make_text_actor(label, font_size, bold);
    text.position = label.position;
    text.anchor = label.anchor;

    // Size of the text on the screen, in pixels
    std::array<int, 4> box{}; // left, right, bottom, top
    vtkTextRenderer *text_renderer = vtkTextRenderer::GetInstance();
    if (text_renderer != nullptr &&
        text_renderer->GetBoundingBox(text.actor->GetTextProperty(), label.text, box.data(),
                                      render_window->GetDPI()))
    {
        text.width = box.at(1) - box.at(0);
        text.height = box.at(3) - box.at(2);
    }
    renderer->AddViewProp(text.actor);
    ruler_texts.push_back(std::move(text));
}

void ParticlesPlaygroundPostProcessor::place_ruler_labels()
{
    if (ruler_texts.empty())
    {
        return;
    }
    std::vector<ScreenRectangle> rectangles;
    rectangles.reserve(ruler_texts.size());
    for (const RulerText &text : ruler_texts)
    {
        renderer->SetWorldPoint(text.position.at(0), text.position.at(1), text.position.at(2), 1.0);
        renderer->WorldToDisplay();
        std::array<double, 3> display{};
        renderer->GetDisplayPoint(display.data());
        rectangles.push_back(
            label_rectangle(display.at(0), display.at(1), text.width, text.height, text.anchor));
    }
    const std::vector<bool> kept = keep_labels_apart(rectangles, ruler_label_padding);
    for (std::size_t i = 0; i < ruler_texts.size(); ++i)
    {
        ruler_texts.at(i).actor->SetVisibility(kept.at(i) ? 1 : 0);
    }
}

void ParticlesPlaygroundPostProcessor::set_highlighted_box(std::optional<std::size_t> box_index)
{
    set_highlighted_boxes(box_index.has_value() ? std::vector<std::size_t>{*box_index}
                                                : std::vector<std::size_t>{});
}

std::optional<std::size_t> ParticlesPlaygroundPostProcessor::get_highlighted_box() const
{
    if (highlighted_boxes.empty())
    {
        return std::nullopt;
    }
    return highlighted_boxes.front();
}

void ParticlesPlaygroundPostProcessor::set_highlighted_boxes(
    const std::vector<std::size_t> &box_indices)
{
    // Keep the valid indices, each once, in the order given
    const std::size_t box_count = solver.get_box_regions().size();
    highlighted_boxes.clear();
    for (const std::size_t index : box_indices)
    {
        if (index < box_count && std::find(highlighted_boxes.begin(), highlighted_boxes.end(),
                                           index) == highlighted_boxes.end())
        {
            highlighted_boxes.push_back(index);
        }
    }
    if (box_visibility == BoxVisibility::all)
    {
        build_highlight();
    }
    else
    {
        build_scene(CameraUpdate::keep); // the highlighted box is drawn only while highlighted
    }
}

void ParticlesPlaygroundPostProcessor::set_marker(std::optional<Real3> point)
{
    set_markers(point.has_value() ? std::vector<Real3>{*point} : std::vector<Real3>{});
}

std::optional<Real3> ParticlesPlaygroundPostProcessor::get_marker() const
{
    if (marker_points.empty())
    {
        return std::nullopt;
    }
    return marker_points.front();
}

void ParticlesPlaygroundPostProcessor::set_markers(std::vector<Real3> points)
{
    marker_points = std::move(points);
    build_marker();
}

void ParticlesPlaygroundPostProcessor::build_marker()
{
    for (const auto &actor : marker_actors)
    {
        renderer->RemoveActor(actor);
    }
    marker_actors.clear();
    const auto &boxes = solver.get_box_regions();
    if (marker_points.empty() || boxes.empty())
    {
        return;
    }
    // The size of the scene: the largest dimension of the box that holds all the box regions
    Real3 lower = boxes.front().get_box_lower_bounds();
    Real3 upper = boxes.front().get_box_upper_bounds();
    for (const PlaygroundSmartBoxDefinition &box : boxes)
    {
        const Real3 box_lower = box.get_box_lower_bounds();
        const Real3 box_upper = box.get_box_upper_bounds();
        lower = {
            std::min(lower.x, box_lower.x),
            std::min(lower.y, box_lower.y),
            std::min(lower.z, box_lower.z),
        };
        upper = {
            std::max(upper.x, box_upper.x),
            std::max(upper.y, box_upper.y),
            std::max(upper.z, box_upper.z),
        };
    }
    const double size = std::max({upper.x - lower.x, upper.y - lower.y, upper.z - lower.z});

    for (const Real3 &point : marker_points)
    {
        auto const sphere = vtkSmartPointer<vtkSphereSource>::New();
        sphere->SetCenter(point.x, point.y, point.z);
        sphere->SetRadius(marker_size_fraction * size);
        sphere->SetThetaResolution(24);
        sphere->SetPhiResolution(24);
        auto const mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(sphere->GetOutputPort());
        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->GetProperty()->SetColor(highlight_color.at(0), highlight_color.at(1),
                                       highlight_color.at(2));
        renderer->AddActor(actor);
        marker_actors.push_back(std::move(actor));
    }
}

void ParticlesPlaygroundPostProcessor::set_box_visibility(BoxVisibility visibility)
{
    box_visibility = visibility;
    build_scene(CameraUpdate::keep);
}

void ParticlesPlaygroundPostProcessor::build_highlight()
{
    if (highlight_actor != nullptr)
    {
        renderer->RemoveActor(highlight_actor);
        highlight_actor = nullptr;
    }

    const auto &boxes = solver.get_box_regions();
    std::vector<PlaygroundSmartBoxDefinition> highlighted;
    for (const std::size_t index : highlighted_boxes)
    {
        if (index < boxes.size())
        {
            highlighted.push_back(boxes.at(index));
        }
    }
    if (highlighted.empty())
    {
        return;
    }

    // All the highlighted boxes in one actor, like the other edges
    const BoxGeometry geometry = make_box_geometry(highlighted);
    highlight_actor = make_edge_actor(geometry.edges);
    vtkProperty *property = highlight_actor->GetProperty();
    property->SetColor(highlight_color.at(0), highlight_color.at(1), highlight_color.at(2));
    property->SetLineWidth(highlight_line_width);
    // The highlight lies exactly on the black edges: draw it in front of them.
    highlight_actor->GetMapper()->SetRelativeCoincidentTopologyLineOffsetParameters(0.0, -8.0);
    renderer->AddActor(highlight_actor);
}

void ParticlesPlaygroundPostProcessor::load_geometries(
    const std::vector<GeometryDefinition> &definitions)
{
    std::vector<GeometryView> loaded;
    loaded.reserve(definitions.size());
    for (const GeometryDefinition &definition : definitions)
    {
        GeometryView view;
        view.name = definition.get_name();
        view.path = geometry_file_path(definition, geometry_folder);
        view.maximum_edge_size = definition.get_maximum_edge_size();
        std::error_code no_time; // a missing file has no time: the import says why
        view.read_at = std::filesystem::last_write_time(view.path, no_time);
        const auto known =
            std::find_if(geometries.begin(), geometries.end(),
                         [&view](const GeometryView &other)
                         {
                             return other.path == view.path && other.read_at == view.read_at &&
                                    other.maximum_edge_size == view.maximum_edge_size;
                         });
        if (!no_time && known != geometries.end() && known->error.empty())
        {
            const std::string name = view.name; // the same file under another name
            view = *known;
            view.name = name;
        }
        else
        {
            try
            {
                ImportedGeometry imported = import_geometry(view.path, view.maximum_edge_size);
                view.triangles = std::move(imported.triangles);
                view.original_count = imported.original_count;
                view.original_maximum_edge = imported.original_maximum_edge;
                view.warning = std::move(imported.warning);
            }
            catch (const std::exception &error)
            {
                view.error = error.what();
            }
        }
        loaded.push_back(std::move(view));
    }
    geometries = std::move(loaded);
}

void ParticlesPlaygroundPostProcessor::set_highlighted_geometries(
    std::vector<std::size_t> geometry_indices)
{
    highlighted_geometries = std::move(geometry_indices);
    build_geometries();
}

void ParticlesPlaygroundPostProcessor::build_geometries()
{
    for (const auto &actor : geometry_actors)
    {
        renderer->RemoveActor(actor);
    }
    geometry_actors.clear();
    for (std::size_t geometry_id = 0; geometry_id < geometries.size(); ++geometry_id)
    {
        const std::vector<Triangle> &triangles = geometries[geometry_id].triangles;
        if (triangles.empty())
        {
            continue;
        }
        auto const points = vtkSmartPointer<vtkPoints>::New();
        points->SetDataTypeToDouble();
        auto const cells = vtkSmartPointer<vtkCellArray>::New();
        for (const Triangle &triangle : triangles)
        {
            std::array<vtkIdType, 3> ids{};
            std::size_t corner = 0;
            for (const Real3 &vertex : {triangle.a, triangle.b, triangle.c})
            {
                ids.at(corner++) = points->InsertNextPoint(vertex.x, vertex.y, vertex.z);
            }
            cells->InsertNextCell(3, ids.data());
        }
        auto const surface = vtkSmartPointer<vtkPolyData>::New();
        surface->SetPoints(points);
        surface->SetPolys(cells);
        auto const mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(surface);
        mapper->StaticOn();

        const bool highlighted =
            std::find(highlighted_geometries.begin(), highlighted_geometries.end(), geometry_id) !=
            highlighted_geometries.end();
        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        vtkProperty *property = actor->GetProperty();
        property->SetColor(geometry_color.at(0), geometry_color.at(1), geometry_color.at(2));
        property->SetOpacity(geometry_opacity);
        property->SetEdgeVisibility(1);
        const std::array<double, 3> edges =
            highlighted ? highlight_color : std::array<double, 3>{0.0, 0.0, 0.0};
        property->SetEdgeColor(edges.at(0), edges.at(1), edges.at(2));
        property->SetLineWidth(highlighted ? geometry_highlight_width : geometry_edge_width);
        renderer->AddActor(actor);
        geometry_actors.push_back(std::move(actor));
    }
}

void ParticlesPlaygroundPostProcessor::reset_camera()
{
    vtkCamera *camera = renderer->GetActiveCamera();
    camera->SetFocalPoint(0.0, 0.0, 0.0);
    camera->SetPosition(0.0, 0.0, 1.0);
    camera->SetViewUp(0.0, 1.0, 0.0);
    camera->Azimuth(initial_azimuth_degrees);
    camera->Elevation(initial_elevation_degrees);
    camera->OrthogonalizeViewUp();

    // Moves the camera back along its view direction until everything is in view: what is
    // drawn (boxes, ruler) and also the boxes that are not drawn now.
    std::array<double, 6> bounds{};
    renderer->ComputeVisiblePropBounds(bounds.data());
    bool has_bounds = vtkMath::AreBoundsInitialized(bounds.data()) != 0;
    for (const PlaygroundSmartBoxDefinition &box : solver.get_box_regions())
    {
        const Real3 lower = box.get_box_lower_bounds();
        const Real3 upper = box.get_box_upper_bounds();
        const std::array<double, 6> box_bounds{
            lower.x, upper.x, lower.y, upper.y, lower.z, upper.z,
        };
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            const std::size_t low = 2 * axis;
            const std::size_t high = low + 1;
            bounds.at(low) =
                has_bounds ? std::min(bounds.at(low), box_bounds.at(low)) : box_bounds.at(low);
            bounds.at(high) =
                has_bounds ? std::max(bounds.at(high), box_bounds.at(high)) : box_bounds.at(high);
        }
        has_bounds = true;
    }
    if (has_bounds)
    {
        renderer->ResetCamera(bounds.data());
    }
    else
    {
        renderer->ResetCamera();
    }
}

void ParticlesPlaygroundPostProcessor::show()
{
    const std::string title = "ParticlesPlayground2 - " + solver.get_project_name();
    render_window->SetWindowName(title.c_str());

    auto const interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
    auto const style = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    interactor->SetInteractorStyle(style);
    interactor->SetRenderWindow(render_window);

    render_window->Render();
    interactor->Start();

    render_window->SetInteractor(nullptr);
}

void ParticlesPlaygroundPostProcessor::start_recording(const std::filesystem::path &mp4_path,
                                                       int frames_per_second)
{
    if (frames_per_second <= 0)
    {
        throw std::runtime_error("video: the rate must be greater than 0 frames per second");
    }
    (void)finish_recording();
    video_path = mp4_path;
    video_rate = frames_per_second;
    video_window_size = {0, 0};
    recording = true; // the file is opened with the first frame, which gives its size
}

void ParticlesPlaygroundPostProcessor::record_frame()
{
    if (!recording)
    {
        throw std::runtime_error("video: not recording");
    }
    // The render window as an image (its back buffer, just rendered), bottom row first
    render_window->Render();
    auto const frames = vtkSmartPointer<vtkWindowToImageFilter>::New();
    frames->SetInput(render_window);
    frames->SetInputBufferTypeToRGB();
    frames->ReadFrontBufferOff();
    frames->Update();
    vtkImageData *image = frames->GetOutput();
    std::array<int, 3> dimensions{};
    image->GetDimensions(dimensions.data());

    if (!video.is_open())
    {
        const int width = dimensions[0] - (dimensions[0] % 16); // H.264: blocks of 16 pixels
        const int height = dimensions[1] - (dimensions[1] % 2); // and 4:2:0 color
        if (width < 16 || height < 2)
        {
            throw std::runtime_error("video: the 3D view is too small to record");
        }
        video_window_size = {dimensions[0], dimensions[1]};
        video.open(video_path, width, height, video_rate);
    }
    else if (dimensions[0] != video_window_size[0] || dimensions[1] != video_window_size[1])
    {
        throw std::runtime_error("video: the 3D view changed size while recording");
    }

    // The frame: the bottom rows of the window, its left columns
    const auto *pixels = static_cast<const std::uint8_t *>(image->GetScalarPointer());
    const auto window_width = static_cast<std::size_t>(dimensions[0]);
    std::array<int, 2> size{};
    size = {
        (video_window_size[0] - (video_window_size[0] % 16)),
        (video_window_size[1] - (video_window_size[1] % 2)),
    };
    const auto width = static_cast<std::size_t>(size[0]);
    const auto height = static_cast<std::size_t>(size[1]);
    std::vector<std::uint8_t> rgb(width * height * 3);
    for (std::size_t row = 0; row < height; ++row)
    {
        std::copy_n(pixels + (row * window_width * 3), width * 3, // NOLINT: VTK image rows
                    rgb.begin() + static_cast<std::ptrdiff_t>(row * width * 3));
    }
    video.add_frame(rgb);
}

std::size_t ParticlesPlaygroundPostProcessor::finish_recording()
{
    if (!recording)
    {
        return 0;
    }
    recording = false; // not recording any more, even if closing fails
    const std::size_t frames = video.get_frame_count();
    video.close();
    return frames;
}

void ParticlesPlaygroundPostProcessor::save_screenshot(const std::filesystem::path &png_path)
{
    render_window->SetOffScreenRendering(1);
    render_window->Render();

    auto const image_filter = vtkSmartPointer<vtkWindowToImageFilter>::New();
    image_filter->SetInput(render_window);
    image_filter->SetInputBufferTypeToRGB();
    image_filter->ReadFrontBufferOff();
    image_filter->Update();

    auto const writer = vtkSmartPointer<vtkPNGWriter>::New();
    writer->SetFileName(png_path.string().c_str());
    writer->SetInputConnection(image_filter->GetOutputPort());
    writer->Write();

    render_window->SetOffScreenRendering(0);

    if (writer->GetErrorCode() != 0 || !std::filesystem::exists(png_path))
    {
        throw std::runtime_error("Could not write the screenshot: " + png_path.string());
    }
}
