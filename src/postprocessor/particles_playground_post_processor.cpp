#include <postprocessor/particles_playground_post_processor.h>

#include <postprocessor/box_geometry.h>
#include <postprocessor/ruler_geometry.h>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCamera.h>
#include <vtkCommand.h>
#include <vtkDoubleArray.h>
#include <vtkGlyph3DMapper.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkSphereSource.h>
#include <vtkMath.h>
#include <vtkTextProperty.h>
#include <vtkTextRenderer.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkMapper.h>
#include <vtkPNGWriter.h>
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
    set_configuration(ParticlesPlaygroundConfiguration::read_file(json_path), CameraUpdate::reset);
}

void ParticlesPlaygroundPostProcessor::set_configuration(
    const ParticlesPlaygroundConfiguration &configuration, CameraUpdate camera)
{
    solver.set_configuration(configuration);
    ruler_divisions = configuration.get_domain_ruler_divisions();
    particles_opacity = configuration.get_particles_opacity();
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
    ruler_texts.clear();
    if (particles_actor != nullptr)
    {
        particles_actor->GetProperty()->SetOpacity(particles_opacity);
        renderer->AddActor(particles_actor);
    }

    const auto &boxes = solver.get_box_regions();
    // Boxes that do not exist anymore are not highlighted
    highlighted_boxes.erase(std::remove_if(highlighted_boxes.begin(), highlighted_boxes.end(),
                                           [&boxes](std::size_t index)
                                           { return index >= boxes.size(); }),
                            highlighted_boxes.end());
    if (boxes.empty())
    {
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

    // One point per particle, with its diameter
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
