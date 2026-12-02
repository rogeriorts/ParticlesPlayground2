#include <postprocessor/particles_playground_post_processor.h>

#include <postprocessor/box_geometry.h>

#include <stdexcept>
#include <string>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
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
} // namespace

ParticlesPlaygroundPostProcessor::ParticlesPlaygroundPostProcessor()
    : renderer(vtkSmartPointer<vtkRenderer>::New()),
      render_window(vtkSmartPointer<vtkRenderWindow>::New())
{
    render_window->SetSize(default_window_width, default_window_height);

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
}

ParticlesPlaygroundPostProcessor::~ParticlesPlaygroundPostProcessor() = default;

void ParticlesPlaygroundPostProcessor::read_configuration_file(
    const std::filesystem::path &json_path)
{
    solver.read_configuration_file(json_path);
    build_scene();
}

void ParticlesPlaygroundPostProcessor::build_scene()
{
    renderer->RemoveAllViewProps();

    const auto &boxes = solver.get_box_regions();
    if (boxes.empty())
    {
        return;
    }

    const BoxGeometry geometry = make_box_geometry(boxes);
    renderer->AddActor(make_face_actor(geometry.faces));
    renderer->AddActor(make_edge_actor(geometry.edges));

    reset_camera();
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

    // Moves the camera back along its view direction until all the actors are in view.
    renderer->ResetCamera();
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
