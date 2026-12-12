#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <data/geometry_definition.h>
#include <data/triangle.h>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <postprocessor/mp4_writer.h>
#include <postprocessor/ruler_geometry.h>
#include <solver/particles_playground_solver.h>
#include <solver/quantities_manager.h>
#include <vector>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkGlyph3DMapper.h>
#include <vtkLookupTable.h>
#include <vtkPolyData.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkTextActor.h>
#include <vtkSmartPointer.h>

// What happens to the camera when the scene is rebuilt.
enum class CameraUpdate : std::uint8_t
{
    reset, // frame all the boxes again (opening a file)
    keep,  // leave the view where the user put it (editing a value)
};

// Which box regions are drawn.
enum class BoxVisibility : std::uint8_t
{
    all,                    // every box (the ppg_postprocessor viewer)
    domain_and_highlighted, // the domain box and the highlighted box (the user interface)
};

// A geometry of the configuration as the view has it: its STL file and what was read from it.
struct GeometryView
{
    std::string name;
    std::filesystem::path path;
    std::optional<Real> maximum_edge_size;   // of the configuration
    std::vector<Triangle> triangles;         // of the simulation; none if it failed
    std::size_t original_count{0};           // triangles of the file
    Real original_maximum_edge{0};           // m
    std::string warning;                     // a maximum edge size that could not be used
    std::string error;                       // why there are no triangles, empty otherwise
    std::filesystem::file_time_type read_at; // the file time when it was read
};

// Shows the content of a configuration file in a 3D window (VTK).
// It draws the box regions (transparent faces and black 3 pixel edges) and, on the domain box, a
// ruler with the x, y and z coordinates along its edges from the lower corner. The camera starts
// with every box in view. One box can be highlighted (the box selected in the user interface).
// The geometries (STL files) are drawn as translucent gray surfaces with the edges of their
// triangles: the triangles of the simulation (subdivided to the maximum edge size).
// Particles (the quantities of an output, e.g. read back from output0.h5) are drawn as spheres
// of their size.
class ParticlesPlaygroundPostProcessor
{
  public:
    // Look of the scene
    static constexpr double face_opacity = 0.3;
    static constexpr double edge_line_width = 3.0;
    static constexpr double highlight_line_width = 6.0;
    static constexpr std::array<double, 3> highlight_color{0.85, 0.1, 0.1};
    static constexpr double ruler_line_width = 2.0;
    static constexpr double marker_size_fraction = 0.015;
    static constexpr int ruler_label_font_size = 14;
    static constexpr int ruler_title_font_size = 20;
    // Smallest gap between two ruler labels on the screen; a label closer than this to a more
    // important one is hidden for that frame.
    static constexpr double ruler_label_padding = 4.0;
    static constexpr std::array<double, 3> particle_color{0.2, 0.45, 0.85};
    // The geometries: their surfaces and the width of the triangle edges (black, or
    // highlight_color when highlighted)
    static constexpr std::array<double, 3> geometry_color{0.6, 0.63, 0.68};
    static constexpr double geometry_opacity = 0.5;
    static constexpr float geometry_edge_width = 1.0F;
    static constexpr float geometry_highlight_width = 2.0F;
    // Diameter of the particles of an output without PARTICLE_SIZES, in m
    static constexpr double default_particle_diameter = 0.01;
    // The colors of a quantity: from blue (smallest value) to red (largest), as hues of HSV
    static constexpr double color_low_hue = 0.667;
    static constexpr double color_high_hue = 0.0;
    // The color bar: bottom left corner, in fractions of the view
    static constexpr std::array<double, 2> color_bar_position{0.04, 0.03};
    static constexpr std::array<double, 2> color_bar_size{0.35, 0.15};
    static constexpr int color_bar_font_size = 14;
    // Name of the point array that holds the value that colors each particle
    static constexpr const char *color_array_name = "color";
    // Facets of each particle sphere, around and from pole to pole: few, as there can be many
    static constexpr int particle_sphere_theta_resolution = 12;
    static constexpr int particle_sphere_phi_resolution = 8;
    static constexpr int default_window_width = 1280;
    static constexpr int default_window_height = 800;

    // Uses its own render window (a separate window, or off screen for screenshots).
    ParticlesPlaygroundPostProcessor();
    // Draws into a render window that belongs to someone else, e.g. the one inside the Qt
    // widget of the user interface.
    explicit ParticlesPlaygroundPostProcessor(vtkSmartPointer<vtkRenderWindow> window);
    ~ParticlesPlaygroundPostProcessor();
    ParticlesPlaygroundPostProcessor(const ParticlesPlaygroundPostProcessor &) = delete;
    ParticlesPlaygroundPostProcessor &operator=(const ParticlesPlaygroundPostProcessor &) = delete;
    ParticlesPlaygroundPostProcessor(ParticlesPlaygroundPostProcessor &&) = delete;
    ParticlesPlaygroundPostProcessor &operator=(ParticlesPlaygroundPostProcessor &&) = delete;

    // Reads the configuration file and builds the scene from it.
    // Throws what ParticlesPlaygroundConfiguration::read_file throws. On error the scene is left
    // as it was.
    void read_configuration_file(const std::filesystem::path &json_path);

    // Shows a configuration that is already in memory (for example one being edited in the user
    // interface): the scene is rebuilt from it. Use CameraUpdate::keep while editing, so the
    // view does not jump.
    void set_configuration(const ParticlesPlaygroundConfiguration &configuration,
                           CameraUpdate camera = CameraUpdate::reset);

    // Points the camera at the scene from the starting angle, with every box in view (also the
    // boxes that are not drawn, so selecting one later does not need a camera move).
    void reset_camera();

    // Highlights boxes (thick colored edges): the boxes selected in the user interface.
    // Indices that are not boxes are dropped. The highlight is kept when the scene is rebuilt,
    // for the boxes that still exist.
    void set_highlighted_boxes(const std::vector<std::size_t> &box_indices);
    [[nodiscard]] const std::vector<std::size_t> &get_highlighted_boxes() const
    {
        return highlighted_boxes;
    }
    // One box, or none: same as set_highlighted_boxes with zero or one index.
    void set_highlighted_box(std::optional<std::size_t> box_index);
    // The first highlighted box, if any.
    [[nodiscard]] std::optional<std::size_t> get_highlighted_box() const;

    // The folder the relative STL paths of the geometries are taken from: the folder of the
    // configuration file. Set it before set_configuration (read_configuration_file does).
    void set_geometry_folder(std::filesystem::path folder)
    {
        geometry_folder = std::move(folder);
    }
    // The geometries of the configuration, in order, with what was read from their files. A file
    // that cannot be read does not stop the others: its entry has the error and is not drawn.
    // Files are read again only when they change.
    [[nodiscard]] const std::vector<GeometryView> &get_geometries() const
    {
        return geometries;
    }
    // Draws the edges of these geometries in the highlight color (the ones selected in the user
    // interface); indices that are not geometries are ignored.
    void set_highlighted_geometries(std::vector<std::size_t> geometry_indices);
    // The actor of each geometry that is drawn (none for one without triangles), for the tests
    [[nodiscard]] const std::vector<vtkSmartPointer<vtkActor>> &get_geometry_actors() const
    {
        return geometry_actors;
    }

    // Shows points as small spheres in the highlight color (the seed points of the selected
    // volumetric sources). Their radius is marker_size_fraction of the largest dimension of all
    // the box regions. Kept when the scene is rebuilt.
    void set_markers(std::vector<Real3> points);
    [[nodiscard]] const std::vector<Real3> &get_markers() const
    {
        return marker_points;
    }
    // One point, or none: same as set_markers with zero or one point.
    void set_marker(std::optional<Real3> point);
    // The first marked point, if any.
    [[nodiscard]] std::optional<Real3> get_marker() const;

    // Shows the particles of `quantities` (the CPU copies of PARTICLE_POSITIONS and
    // PARTICLE_SIZES, one entry per particle of PARTICLE_DATA), each as a sphere whose diameter
    // is its size, in the opacity of the configuration (particles > visualization_settings >
    // opacity). Every enabled quantity saved on disk is kept with the particles (a point array
    // named after it), so the particles can be colored by any of them: see
    // particles > visualization_settings > color_by / color_component. A colored view has a color
    // bar in the bottom left corner, titled with coloring_label(). They are drawn with one
    // vtkGlyph3DMapper (the same sphere copied at every point, by the GPU), so many particles stay
    // fast. The data is copied: `quantities` can go away. Kept when the scene is rebuilt; replaced
    // by the next call. Without positions, the particles are removed. The camera does not move.
    // Removed particles (PARTICLE_IS_ACTIVE false: they left the domain) are shown too.
    void set_particles(const QuantitiesManager &quantities);
    // Removes the particles
    void clear_particles();
    // The number of particles shown (all of them, active or not)
    [[nodiscard]] std::size_t get_particle_count() const
    {
        return particle_count;
    }
    [[nodiscard]] double get_particles_opacity() const
    {
        return particles_opacity;
    }
    // The actor of the particles (null without particles), for the tests
    [[nodiscard]] vtkActor *get_particles_actor() const
    {
        return particles_actor.Get();
    }
    // What colors the particles (from the configuration)
    [[nodiscard]] const ParticleColoring &get_particles_coloring() const
    {
        return particles_coloring;
    }
    // The color bar and its label (coloring_label(), just above it), null when the particles
    // are not colored by a quantity (solid color, no particles, or the shown particles do not
    // have that quantity)
    [[nodiscard]] vtkScalarBarActor *get_color_bar() const
    {
        return color_bar.Get();
    }
    [[nodiscard]] vtkTextActor *get_color_bar_title() const
    {
        return color_bar_title.Get();
    }

    // Which boxes are drawn (default: all). The camera does not move.
    void set_box_visibility(BoxVisibility visibility);
    [[nodiscard]] BoxVisibility get_box_visibility() const
    {
        return box_visibility;
    }
    // Positions in box_regions of the boxes drawn now, in order.
    [[nodiscard]] std::vector<std::size_t> get_shown_boxes() const;

    // Number of divisions of the ruler on the domain box (from the configuration).
    [[nodiscard]] int get_ruler_divisions() const
    {
        return ruler_divisions;
    }

    // Opens the window and runs the interaction loop until the window is closed.
    void show();

    // --- video ------------------------------------------------------------------------
    // Records the 3D view into an MP4 video (H.264, see Mp4Writer): start_recording, then
    // record_frame for each picture (it renders the scene and adds what the render window
    // shows), then finish_recording. The frames are cut to a width that is a multiple of 16 and
    // an even height (what H.264 needs: at most 15 columns and 1 row are left out, on the right
    // and at the top), and every frame must have the size of the first one.
    // Throws std::runtime_error if the rate is not above 0 (the file is created by the first
    // frame).
    void start_recording(const std::filesystem::path &mp4_path, int frames_per_second);
    [[nodiscard]] bool is_recording() const
    {
        return recording;
    }
    // Throws std::runtime_error if not recording, the frame cannot be encoded or written, or the
    // view changed size since the first frame.
    void record_frame();
    // Closes the file; returns the number of frames. Throws std::runtime_error if it cannot be
    // written. Does nothing (returns 0) when not recording.
    std::size_t finish_recording();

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
    // A text of the ruler, with its size on the screen (measured once, it does not change).
    struct RulerText
    {
        vtkSmartPointer<vtkBillboardTextActor3D> actor;
        std::array<double, 3> position{};
        LabelAnchor anchor{LabelAnchor::centered};
        double width{0.0};
        double height{0.0};
    };

    void build_scene(CameraUpdate camera);
    void build_highlight();
    // Reads the STL files of `definitions` into `geometries`, keeping those already read
    void load_geometries(const std::vector<GeometryDefinition> &definitions);
    void build_geometries();
    void build_marker();
    void build_ruler();
    void add_ruler_text(const RulerLabel &label, int font_size, bool bold);
    // Runs before every frame: hides the ruler labels that would cover a more important one.
    void place_ruler_labels();
    [[nodiscard]] bool is_box_shown(std::size_t box_index) const;

    ParticlesPlaygroundSolver solver;
    // Colors the particles as particles_coloring says (or in one color), and makes the color bar
    void apply_particle_coloring();
    void remove_color_bar();

    vtkSmartPointer<vtkActor> particles_actor; // built by set_particles, re-added by build_scene
    vtkSmartPointer<vtkPolyData> particles_cloud;
    vtkSmartPointer<vtkGlyph3DMapper> particles_mapper;
    vtkSmartPointer<vtkLookupTable> particles_lookup_table;
    vtkSmartPointer<vtkScalarBarActor> color_bar; // null when not colored by a quantity
    vtkSmartPointer<vtkTextActor> color_bar_title;
    std::size_t particle_count{0};
    double particles_opacity{ParticlesPlaygroundConfiguration::default_particles_opacity};
    ParticleColoring particles_coloring;
    int ruler_divisions{ParticlesPlaygroundConfiguration::default_ruler_divisions};
    std::filesystem::path geometry_folder;
    std::vector<GeometryView> geometries;
    std::vector<vtkSmartPointer<vtkActor>> geometry_actors;
    std::vector<std::size_t> highlighted_geometries;
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkRenderWindow> render_window;
    vtkSmartPointer<vtkActor> highlight_actor;
    std::vector<vtkSmartPointer<vtkActor>> marker_actors;
    std::vector<Real3> marker_points;
    std::vector<std::size_t> highlighted_boxes; // valid indices, each once
    BoxVisibility box_visibility{BoxVisibility::all};
    // Axis titles first, then the tick labels in the order of ruler_label_priority()
    std::vector<RulerText> ruler_texts;
    unsigned long label_observer{0};
    // while recording: the render window, as an image cut to an even size, to the writer
    // while recording
    bool recording{false};
    Mp4Writer video;
    std::filesystem::path video_path;
    int video_rate{0};
    std::array<int, 2> video_window_size{0, 0}; // of the first frame, before the cut
};
