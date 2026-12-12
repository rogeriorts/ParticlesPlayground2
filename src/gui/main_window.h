#pragma once

#include <QMainWindow>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <gui/configuration_document.h>
#include <gui/session_log.h>
#include <memory>
#include <optional>
#include <string>
#include <postprocessor/particles_playground_post_processor.h>

class QAction;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class MixedValueSpinBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPoint;
class QPushButton;
class QSlider;
class QTimer;
class QToolButton;
class QRadioButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QVTKOpenGLNativeWidget;

// The items of the project tree. Each top-level key of the configuration file is one top-level
// item (Project for project_name, Regions for box_regions, Geometries for geometries, Domain for
// domain, Sources for sources, Global Settings for global_settings, Solver for solver, Particles
// for particles); a list in the file shows its entries as children (one Box item per box region,
// one Source item per volumetric source).
enum class TreeNode : std::uint8_t
{
    none,
    project,
    regions,
    domain,
    box,
    sources,
    source,
    materials,
    fluid_material,
    solid_material,
    particle_groups,
    particle_group,
    global_settings,
    solver,
    particles,
    geometries,
    geometry,
};

// What is selected in the project tree. index is the box (TreeNode::box), the volumetric
// source (TreeNode::source) or the material in the list of its kind (TreeNode::fluid_material,
// TreeNode::solid_material), the particle group (TreeNode::particle_group) or the geometry
// (TreeNode::geometry); it is not used
// for the other items.
struct TreeSelection
{
    TreeNode node{TreeNode::none};
    std::size_t index{0};
};

// The ParticlesPlayground2 window, from left to right: the project tree, the Settings Editor
// (the settings of the selected tree item) and the 3D view. The 3D view draws the domain box
// (with its ruler) and the selected box region only. Kept thin on purpose: every edit goes
// to ConfigurationDocument (which validates it), and then the widgets and the 3D view are
// refreshed from the document.
class MainWindow : public QMainWindow
{
    Q_OBJECT

  public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    Q_DISABLE_COPY_MOVE(MainWindow)

    // Opens a configuration file. Shows a message box and returns false on error.
    bool open_file(const QString &path);

    // Saves the pictures of the window used in the user manual into `folder` (ui_project.png,
    // ui_box_region.png, ui_domain.png, ui_add_box_region.png, ui_add_volumetric_source.png,
    // ui_volumetric_source.png, ui_global_settings.png, ui_solver.png, ui_particles.png, ...),
    // selecting the tree items from the code. The window draws itself into the images: no mouse,
    // keyboard or screen capture is used, so other windows can never end up in them. Returns false
    // if a file cannot be written.
    bool save_manual_screenshots(const QString &folder);

    // Starts the session log: its header, and (when write_file is true) a log file for this
    // session in %LOCALAPPDATA%\ParticlesPlayground2\logs. Call once, before opening a file.
    void start_session_log(bool write_file);

    // The sizes of the parts of the window (window, project tree, Settings Editor, 3D view,
    // Session Log) and whether the Session Log is shown are remembered from the last session.
    // Call restore_layout() once, before showing the window; the layout is then saved when the
    // window closes. Without it (the --manual-screenshots mode) the default layout is used.
    void restore_layout();

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    // --- building the window ------------------------------------------------------
    void build_menus();
    QWidget *build_project_tree();
    QWidget *build_settings_editor();
    QWidget *build_project_page();
    QWidget *build_domain_page();
    QWidget *build_global_settings_page();
    QWidget *build_solver_page();
    QWidget *build_particles_page();
    QWidget *build_box_page();
    QWidget *build_source_page();
    QWidget *build_material_page();
    QWidget *build_group_page();
    QWidget *build_geometry_page();
    QWidget *build_session_log_panel();
    // The 3D view with the playback bar on top of it: buttons, slider, list of outputs, Record
    QWidget *build_view_panel();

    // --- playback of the outputs ------------------------------------------------------
    // <folder of the configuration file>/<project_name>: where the outputs are
    [[nodiscard]] std::filesystem::path project_folder() const;
    // Reads outputs/timeset.h5 (if any) and lists its outputs ("3  (t = 0.03 s)"), with
    // `output_to_show` selected in the list (it is not loaded here). Stops playing.
    void refresh_outputs(std::optional<int> output_to_show);
    // Loads output `index` from disk and shows its particles; false (red status message) if it
    // cannot be read or does not exist.
    bool show_output(int index);
    void update_playback_controls();
    void on_play();
    void on_playback_tick();
    void stop_playing();
    // Asks for a file name, then records every output into an MP4 video
    void on_record();
    // Shows every output from the first to the last and records each as a frame of the video
    // `path` (video_frames_per_second); the window repaints but takes no input meanwhile.
    bool record_video(const QString &path);
    // Back to the default sizes, with the Session Log shown (View > Reset layout)
    void reset_layout();
    void save_layout() const;

    // --- files ------------------------------------------------------------------
    void new_file();
    void open_with_dialog();
    bool save();
    bool save_as();
    // Asks what to do with unsaved changes. Returns false if the user cancels.
    bool confirm_discard_changes();

    // --- showing the document -------------------------------------------------------
    // Fills the tree, the Settings Editor and the 3D view from the document, and selects
    // `selection` (for a box past the end: the last box, or Regions if there are no boxes).
    // `also_selected`: other items to select with it (a multi-selection kept after an edit).
    void refresh(CameraUpdate camera, TreeSelection selection,
                 const std::vector<TreeSelection> &also_selected = {});
    void refresh_settings_editor();
    // The page of the selected box regions (or volumetric sources); `lead` is the one whose way
    // of being defined is shown. A field whose value differs between them shows "(several)".
    void refresh_box_page(const std::vector<std::size_t> &boxes, std::size_t lead);
    void refresh_source_page(const std::vector<std::size_t> &sources, std::size_t lead);
    void refresh_material_page(MaterialType type, const std::vector<std::size_t> &materials,
                               std::size_t lead);
    void refresh_group_page(const std::vector<std::size_t> &groups, std::size_t lead);
    void refresh_geometry_page(const std::vector<std::size_t> &geometries, std::size_t lead);
    // Writes in the Session Log what was read from each STL file (or why not), when it changed
    void report_geometries();
    // Shows the selection in the 3D view: the selected box regions, and the box region and the
    // seed point of each selected volumetric source.
    void show_selection_in_3d(const std::vector<TreeSelection> &selection);
    void update_title();
    void update_actions();
    [[nodiscard]] TreeSelection current_selection() const;
    // Every selected item, in tree order.
    [[nodiscard]] std::vector<TreeSelection> selected_items() const;
    // The item the Settings Editor shows: the current item if it is selected, else the first
    // selected item (none if nothing is selected).
    [[nodiscard]] TreeSelection lead_selection() const;
    // The indices of the selected items of one kind (TreeNode::box or TreeNode::source).
    [[nodiscard]] std::vector<std::size_t> selected_indices(TreeNode node) const;
    [[nodiscard]] QTreeWidgetItem *tree_item(TreeSelection selection) const;

    // --- reacting to the user ---------------------------------------------------------
    void on_tree_selection_changed();
    void on_tree_context_menu(const QPoint &position);
    // The actions of the right-click menu of a tree item (none for Project and Domain).
    void fill_tree_menu(QMenu &menu, TreeNode node) const;
    void on_project_name_edited();
    void on_domain_chosen(int combo_index);
    void on_ruler_divisions_edited(int divisions);
    // A coordinate (0, 1, 2) of the gravity typed or stepped in its field
    void on_gravity_component_edited(int axis);
    void on_maximum_expected_velocity_edited();
    void on_kernel_type_chosen(int combo_index);
    void on_simulation_time_edited();
    void on_output_interval_edited();
    void on_run_mode_chosen(int combo_index);
    void on_particles_opacity_edited(double opacity);
    // A choice in the Color by list of the Particles page (its index in coloring_options())
    void on_particles_color_chosen(int combo_index);
    // The Initialize Simulation button
    void on_initialize_simulation();
    // The Start Simulation button
    void on_start_simulation();
    // Runs a solver with the configuration as it is in the window and the project folder
    // <folder of the configuration file>/<project_name> (ParticlesPlaygroundSolver::
    // start_simulation): from the files of Initialize Simulation to the simulation time, in the
    // run mode of the configuration, with an output at each output interval. The status bar
    // shows each output; the window repaints but takes no input meanwhile. At the end, the last
    // output is read back from disk and shown. Returns false (red status message and a log
    // line) on error.
    bool start_simulation();
    // Initializes a solver with the configuration as it is in the window (saved or not; it needs
    // a file path), with the project folder <folder of the configuration file>/<project_name>:
    // the particles of the volumetric sources go to its quantities manager and are written to
    // outputs/output0.h5 and outputs/timeset.h5 (time 0). Then both files are read back into
    // another quantities manager, which is what the 3D view shows. Returns false (with a red
    // status message and a log line) on error; the view then keeps its particles.
    bool initialize_simulation();
    void on_add_box();
    void on_duplicate_box();
    // Deletes the selected box region or volumetric source
    void on_delete_selected();
    void on_add_source();
    void on_add_material(MaterialType type);
    void on_add_particle_group();
    // Asks for one or more STL files and adds a geometry of each
    void on_add_geometry();
    void on_geometry_name_edited();
    // The STL file typed in its field, or chosen with Browse
    void on_geometry_file_edited();
    void on_geometry_browse();
    void on_geometry_edge_size_edited();
    // Writes the original and the simulation geometries into the project folder (when the
    // document has a file)
    void store_geometries();
    void on_group_name_edited();
    void on_group_property_edited(ParticleGroupProperty property, QLineEdit *field);
    void on_group_material_chosen(int combo_index);
    void on_material_name_edited();
    // A material property typed in its field (applied to every selected material of the type)
    void on_material_property_edited(MaterialProperty property, QLineEdit *field);
    // The type of the selected materials, when materials are selected
    [[nodiscard]] std::optional<MaterialType> selected_material_type() const;
    void on_source_name_edited();
    void on_source_box_chosen(int combo_index);
    void on_source_group_chosen(int combo_index);
    void on_seed_mode_clicked(SeedPointMode mode);
    void on_seed_component_edited(int axis);
    // An arrow on a seed point field that shows "(several)": each point moves by delta
    void on_seed_component_shifted(int axis, double delta);
    void on_box_name_edited();
    // `which` is 0 for the first row of the box page (center or lower limit), 1 for the second
    void on_box_component_edited(int which, int axis);
    // An arrow on a box field that shows "(several)": each box moves by delta from its own value
    void on_box_component_shifted(int which, int axis, double delta);
    // What row `which` (0 or 1) of the box page is, for the lead box: center or lower limit,
    // dimensions or upper limit
    [[nodiscard]] BoxVector box_row_vector(int which) const;
    void on_box_mode_clicked(BoxDefinitionMode mode);

    // Runs an edit of the document; the edit returns what to select afterwards. With
    // keep_selection, the other selected items stay selected too (an edit of several items).
    // If the edit is refused, shows why and puts the widgets back to what the document holds.
    void try_edit(const std::function<TreeSelection()> &edit, bool keep_selection = false);
    void show_status(const QString &message);
    void show_error(const QString &message);

    ConfigurationDocument document;
    SessionLog session_log;
    QPlainTextEdit *log_view{nullptr};
    QWidget *log_panel{nullptr};
    QSplitter *panels_splitter{nullptr}; // project tree | Settings Editor | 3D view
    QSplitter *main_splitter{nullptr};   // the panels above, the Session Log below
    bool remember_layout{false};
    QAction *show_log_action{nullptr};

    QVTKOpenGLNativeWidget *view{nullptr};
    std::unique_ptr<ParticlesPlaygroundPostProcessor> post_processor;

    // project tree
    QTreeWidget *tree{nullptr};
    QTreeWidgetItem *project_item{nullptr};
    QTreeWidgetItem *regions_item{nullptr};
    QTreeWidgetItem *geometries_item{nullptr};
    QTreeWidgetItem *domain_item{nullptr};
    QTreeWidgetItem *sources_item{nullptr};
    QTreeWidgetItem *materials_item{nullptr};
    QTreeWidgetItem *groups_item{nullptr};
    QTreeWidgetItem *global_settings_item{nullptr};
    QTreeWidgetItem *solver_item{nullptr};
    QTreeWidgetItem *particles_item{nullptr};

    // actions that depend on the selection
    QAction *add_box_action{nullptr};
    QAction *duplicate_box_action{nullptr};
    QAction *delete_box_action{nullptr}; // deletes the selected box region or source
    QAction *add_source_action{nullptr};
    QAction *add_fluid_material_action{nullptr};
    QAction *add_solid_material_action{nullptr};
    QAction *add_group_action{nullptr};
    QAction *add_geometry_action{nullptr};

    // Settings Editor: one page per kind of tree item
    QLabel *settings_title{nullptr};
    QStackedWidget *settings_pages{nullptr};
    QWidget *empty_page{nullptr};
    QLabel *empty_page_note{nullptr}; // e.g. why items of different kinds cannot be edited
    QWidget *project_page{nullptr};
    QWidget *domain_page{nullptr};
    QWidget *box_page{nullptr};
    QWidget *source_page{nullptr};
    QWidget *material_page{nullptr};
    QWidget *group_page{nullptr};
    QWidget *geometry_page{nullptr};
    QWidget *global_settings_page{nullptr};
    QWidget *solver_page{nullptr};
    QWidget *particles_page{nullptr};

    QLineEdit *project_name_edit{nullptr};
    QComboBox *domain_combo{nullptr};
    QSpinBox *ruler_divisions_spin{nullptr};
    std::array<MixedValueSpinBox *, 3> gravity_fields{}; // x, y, z (never "(several)")
    QLineEdit *maximum_expected_velocity_edit{nullptr};
    QComboBox *kernel_type_combo{nullptr};
    QLineEdit *simulation_time_edit{nullptr};
    QLineEdit *output_interval_edit{nullptr};
    QComboBox *run_mode_combo{nullptr};
    QPushButton *initialize_button{nullptr};
    QPushButton *start_simulation_button{nullptr};

    // the playback bar
    static constexpr int playback_frame_milliseconds = 100; // one output every 0.1 s
    static constexpr int video_frames_per_second = 10;      // one output per frame
    QToolButton *previous_output_button{nullptr};
    QToolButton *play_button{nullptr};
    QToolButton *stop_button{nullptr};
    QToolButton *next_output_button{nullptr};
    QSlider *output_slider{nullptr}; // between the buttons and the list, most of the bar
    QComboBox *output_combo{nullptr};
    QToolButton *record_button{nullptr};
    QTimer *playback_timer{nullptr};
    std::vector<Real> output_times; // of timeset.h5
    bool recording{false};
    QDoubleSpinBox *particles_opacity_spin{nullptr};
    QComboBox *particles_color_combo{nullptr};

    QLineEdit *box_name_edit{nullptr};
    QRadioButton *center_mode_button{nullptr};
    QRadioButton *limits_mode_button{nullptr};
    QLabel *first_vector_label{nullptr};
    QLabel *second_vector_label{nullptr};
    std::array<MixedValueSpinBox *, 3> first_vector{};
    std::array<MixedValueSpinBox *, 3> second_vector{};

    QLineEdit *source_name_edit{nullptr};
    QComboBox *source_box_combo{nullptr};
    QComboBox *source_group_combo{nullptr};
    QRadioButton *seed_center_button{nullptr};
    QRadioButton *seed_custom_button{nullptr};
    std::array<MixedValueSpinBox *, 3> seed_point{};

    QLineEdit *material_name_edit{nullptr};
    QLineEdit *density_edit{nullptr};
    QFormLayout *material_form{nullptr};
    QLineEdit *viscosity_edit{nullptr}; // a fluid only: its row is hidden for a solid

    QLineEdit *geometry_name_edit{nullptr};
    QLineEdit *geometry_file_edit{nullptr};
    QPushButton *geometry_browse_button{nullptr};
    QLineEdit *geometry_edge_size_edit{nullptr};
    QLabel *geometry_information{nullptr};        // its triangles, or why the file cannot be read
    std::vector<std::string> reported_geometries; // the last lines of report_geometries()

    QLineEdit *group_name_edit{nullptr};
    QLineEdit *group_size_edit{nullptr};
    QLineEdit *group_kernel_factor_edit{nullptr};
    QComboBox *group_material_combo{nullptr};
    QLabel *group_smoothing_length{nullptr}; // kernel factor x size, shown for information

    // True while the widgets are being filled from the document: their change signals are
    // ignored, so filling a widget is never mistaken for a user edit.
    bool refreshing{false};
};
