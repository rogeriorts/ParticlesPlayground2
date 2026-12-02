#pragma once

#include <filesystem>
#include <solver/particles_playground_solver.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>

// Shows the content of a configuration file in a 3D window (VTK).
// For now it draws the box regions: transparent faces and black 3 pixel edges. The camera
// starts with every box in view.
class ParticlesPlaygroundPostProcessor
{
  public:
    // Look of the scene
    static constexpr double face_opacity = 0.3;
    static constexpr double edge_line_width = 3.0;
    static constexpr int default_window_width = 1280;
    static constexpr int default_window_height = 800;

    ParticlesPlaygroundPostProcessor();
    ~ParticlesPlaygroundPostProcessor();
    ParticlesPlaygroundPostProcessor(const ParticlesPlaygroundPostProcessor &) = delete;
    ParticlesPlaygroundPostProcessor &operator=(const ParticlesPlaygroundPostProcessor &) = delete;
    ParticlesPlaygroundPostProcessor(ParticlesPlaygroundPostProcessor &&) = delete;
    ParticlesPlaygroundPostProcessor &operator=(ParticlesPlaygroundPostProcessor &&) = delete;

    // Reads the configuration file with the solver and builds the scene from it.
    // Throws what ParticlesPlaygroundSolver::read_configuration_file throws. On error the scene
    // is left as it was.
    void read_configuration_file(const std::filesystem::path &json_path);

    // Opens the window and runs the interaction loop until the window is closed.
    void show();

    // Renders the scene without opening a window and writes it to a png file.
    void save_screenshot(const std::filesystem::path &png_path);

    [[nodiscard]] const ParticlesPlaygroundSolver &get_solver() const
    {
        return solver;
    }

    // VTK objects, exposed so tests can inspect the scene without opening a window.
    [[nodiscard]] vtkRenderer *get_renderer() const
    {
        return renderer.Get();
    }
    [[nodiscard]] vtkRenderWindow *get_render_window() const
    {
        return render_window.Get();
    }

  private:
    void build_scene();
    void reset_camera();

    ParticlesPlaygroundSolver solver;
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkRenderWindow> render_window;
};
