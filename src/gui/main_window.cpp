#include <gui/main_window.h>

#include <solver/geometry_import.h>

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QTimer>
#include <QToolButton>
#include <QEventLoop>
#include <QCloseEvent>
#include <QDir>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStandardPaths>
#include <QTextCursor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <gui/mixed_value_spin_box.h>
#include <solver/io_manager.h>
#include <solver/quantities_manager.h>
#include <solver/particles_playground_solver.h>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <gui/grip_splitter.h>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringList>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVTKOpenGLNativeWidget.h>
#include <QImage>
#include <cstring>
#include <algorithm>
#include <exception>
#include <map>
#include <optional>
#include <filesystem>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkImageData.h>
#include <vtkPNGWriter.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkSmartPointer.h>

namespace
{
constexpr int status_message_milliseconds = 8000;
constexpr int tree_width = 220;
constexpr int settings_editor_width = 400;
constexpr int view_width = 1000;
constexpr int window_height = 820;
constexpr int log_panel_height = 220;
// Where the layout is remembered (Windows registry: HKEY_CURRENT_USER\Software\...)
const char *const settings_organization = "ParticlesPlayground2";
const char *const settings_application = "ppg_gui";
// Smallest sizes a part can be dragged to, in pixels
constexpr int tree_minimum_width = 120;
constexpr int settings_editor_minimum_width = 260;
constexpr int view_minimum_width = 200;
constexpr int top_minimum_height = 240;
constexpr int log_minimum_height = 80;

// What a tree item stands for is stored in the item itself
constexpr int node_role = Qt::UserRole;
constexpr int index_role = Qt::UserRole + 1;

QString to_qstring(const std::string &text)
{
    return QString::fromStdString(text);
}

// Exception messages are const char *, which would otherwise match both overloads
QString to_qstring(const char *text)
{
    return QString::fromUtf8(text);
}

std::filesystem::path to_path(const QString &path)
{
    return {path.toStdWString()};
}

QString to_qstring(const std::filesystem::path &path)
{
    return QString::fromStdWString(path.wstring());
}

// Coordinate number `axis` (0, 1, 2) of a vector
Real coordinate(const Real3 &vector, int axis)
{
    switch (axis)
    {
    case 0:
        return vector.x;
    case 1:
        return vector.y;
    default:
        return vector.z;
    }
}

// The values of several items: a coordinate that is the same in all of them is shown, a
// coordinate that differs shows "(several)" (see MixedValueSpinBox).
void show_vectors(const std::array<MixedValueSpinBox *, 3> &spin_boxes,
                  const std::vector<Real3> &vectors)
{
    for (int axis = 0; axis < 3; ++axis)
    {
        MixedValueSpinBox *spin_box = spin_boxes.at(static_cast<std::size_t>(axis));
        const bool all_same =
            std::all_of(vectors.begin(), vectors.end(), [&](const Real3 &v)
                        { return coordinate(v, axis) == coordinate(vectors.front(), axis); });
        if (all_same && !vectors.empty())
        {
            spin_box->setValue(coordinate(vectors.front(), axis));
        }
        else
        {
            spin_box->set_mixed();
        }
    }
}

// A field for a material property: any number, also in scientific notation ("2e11"), always
// with a dot. Applied when the user presses Enter or leaves the field after typing in it.
QLineEdit *make_number_field(const QString &tooltip)
{
    auto *field = new QLineEdit();
    auto *validator = new QDoubleValidator(field);
    validator->setNotation(QDoubleValidator::ScientificNotation);
    validator->setLocale(QLocale::c());
    field->setValidator(validator);
    field->setToolTip(tooltip);
    return field;
}

// The values of several materials: shown if they are the same, else empty with "(several)"
void show_numbers(QLineEdit *field, const std::vector<Real> &values)
{
    const bool all_same =
        !values.empty() && std::all_of(values.begin(), values.end(),
                                       [&values](Real v) { return v == values.front(); });
    field->setText(all_same ? QString::number(values.front(), 'g', 12) : QString());
    field->setPlaceholderText(all_same ? QString() : QObject::tr("(several)"));
    field->setModified(false);
}

// Two radio buttons showing a choice that may differ between the selected items (none checked)
void show_choice(QRadioButton *first, QRadioButton *second, std::optional<bool> first_chosen)
{
    first->setAutoExclusive(false);
    second->setAutoExclusive(false);
    first->setChecked(first_chosen.value_or(false));
    second->setChecked(first_chosen.has_value() && !*first_chosen);
    first->setAutoExclusive(true);
    second->setAutoExclusive(true);
}

QTreeWidgetItem *make_tree_item(QTreeWidgetItem *parent, const QString &text, TreeNode node,
                                std::size_t index = 0)
{
    auto *item = new QTreeWidgetItem(parent, {text});
    item->setData(0, node_role, static_cast<int>(node));
    item->setData(0, index_role, static_cast<qulonglong>(index));
    return item;
}

// Writes an image as a png file. Our Qt is built without its png feature, so VTK writes it.
bool save_png(const QImage &image, const QString &path)
{
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    if (rgb.isNull())
    {
        return false;
    }
    auto const data = vtkSmartPointer<vtkImageData>::New();
    data->SetDimensions(rgb.width(), rgb.height(), 1);
    data->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
    const auto row_bytes = static_cast<std::size_t>(rgb.width()) * 3;
    for (int row = 0; row < rgb.height(); ++row)
    {
        // VTK images start at the bottom row, Qt images at the top row
        auto *destination =
            static_cast<unsigned char *>(data->GetScalarPointer(0, rgb.height() - 1 - row, 0));
        std::memcpy(destination, rgb.constScanLine(row), row_bytes);
    }
    auto const writer = vtkSmartPointer<vtkPNGWriter>::New();
    writer->SetFileName(path.toStdString().c_str());
    writer->SetInputData(data);
    writer->Write();
    return writer->GetErrorCode() == 0 && QFileInfo::exists(path);
}

// A page of the Settings Editor, in two groups (the project standard):
//   Simulation Settings     (top)    settings that affect the simulation
//   Visualization Settings  (bottom) settings that only change the 3D view; in the
//                                    configuration file they are in "visualization_settings"
// `visualization` may be null: the group then says the item has none. Empty space below.
QWidget *make_page(QWidget *parent, QLayout *simulation, QLayout *visualization)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *simulation_group = new QGroupBox(QObject::tr("Simulation Settings"), page);
    if (simulation == nullptr)
    {
        simulation = new QVBoxLayout();
        auto *none = new QLabel(QObject::tr("This item has no simulation settings."));
        none->setEnabled(false); // drawn grayed out: a note, not a setting
        simulation->addWidget(none);
    }
    simulation_group->setLayout(simulation);
    layout->addWidget(simulation_group);

    auto *visualization_group = new QGroupBox(QObject::tr("Visualization Settings"), page);
    if (visualization == nullptr)
    {
        visualization = new QVBoxLayout();
        auto *none = new QLabel(QObject::tr("This item has no visualization settings."));
        none->setEnabled(false); // drawn grayed out: a note, not a setting
        visualization->addWidget(none);
    }
    visualization_group->setLayout(visualization);
    layout->addWidget(visualization_group);

    layout->addStretch(1);
    return page;
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), panels_splitter(new GripSplitter(Qt::Horizontal)),
      main_splitter(new GripSplitter(Qt::Vertical, this)), view(new QVTKOpenGLNativeWidget(this))
{
    // 3D view: the post processor draws into the render window of the Qt widget.
    auto const render_window = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    view->setRenderWindow(render_window);
    post_processor = std::make_unique<ParticlesPlaygroundPostProcessor>(render_window);
    auto const style = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    view->interactor()->SetInteractorStyle(style);
    // Only the domain (always) and the selected box region (while selected) are drawn
    post_processor->set_box_visibility(BoxVisibility::domain_and_highlighted);

    build_menus();

    // Every part can be resized by dragging the bars between them:
    //   ┌──────────────┬─────────────────┬──────────────┐
    //   │              │                 │ playback bar │
    //   │ Project tree │ Settings Editor │   3D view    │   panels_splitter (left to right)
    //   ├──────────────┴─────────────────┴──────────────┤
    //   │ Session Log                                   │   main_splitter (top to bottom)
    //   └───────────────────────────────────────────────┘

    panels_splitter->addWidget(build_project_tree());
    panels_splitter->addWidget(build_settings_editor());
    panels_splitter->addWidget(build_view_panel());
    panels_splitter->setStretchFactor(2, 1); // a bigger window gives its room to the 3D view

    main_splitter->addWidget(panels_splitter);
    main_splitter->addWidget(build_session_log_panel());
    main_splitter->setStretchFactor(0, 1);

    panels_splitter->widget(0)->setMinimumWidth(tree_minimum_width);
    panels_splitter->widget(1)->setMinimumWidth(settings_editor_minimum_width);
    view->setMinimumWidth(view_minimum_width);
    panels_splitter->setMinimumHeight(top_minimum_height);
    log_panel->setMinimumHeight(log_minimum_height);
    setCentralWidget(main_splitter);

    show_log_action->setCheckable(true);
    show_log_action->setChecked(true);
    connect(show_log_action, &QAction::toggled, log_panel, &QWidget::setVisible);

    reset_layout();

    refresh(CameraUpdate::reset, {TreeNode::project});
    regions_item->setExpanded(true);
    sources_item->setExpanded(true);
    materials_item->setExpanded(true);
    groups_item->setExpanded(true);
    show_status(tr("New configuration. Right-click Regions to add a box region, or open a file "
                   "with File > Open."));
}

MainWindow::~MainWindow() = default;

// --- building the window ---------------------------------------------------------------

void MainWindow::build_menus()
{
    QMenu *file_menu = menuBar()->addMenu(tr("&File"));

    QAction *new_action = file_menu->addAction(tr("&New"));
    new_action->setShortcut(QKeySequence::New);
    connect(new_action, &QAction::triggered, this, &MainWindow::new_file);

    QAction *open_action = file_menu->addAction(tr("&Open..."));
    open_action->setShortcut(QKeySequence::Open);
    connect(open_action, &QAction::triggered, this, &MainWindow::open_with_dialog);

    QAction *save_action = file_menu->addAction(tr("&Save"));
    save_action->setShortcut(QKeySequence::Save);
    connect(save_action, &QAction::triggered, this, [this] { save(); });

    QAction *save_as_action = file_menu->addAction(tr("Save &As..."));
    save_as_action->setShortcut(QKeySequence::SaveAs);
    connect(save_as_action, &QAction::triggered, this, [this] { save_as(); });

    file_menu->addSeparator();
    QAction *quit_action = file_menu->addAction(tr("&Quit"));
    quit_action->setShortcut(QKeySequence::Quit);
    connect(quit_action, &QAction::triggered, this, &QWidget::close);

    // The same actions are in the right-click menu of the project tree
    QMenu *edit_menu = menuBar()->addMenu(tr("&Edit"));
    add_box_action = edit_menu->addAction(tr("&Add box region"));
    add_box_action->setShortcut(QKeySequence(tr("Ctrl+B")));
    connect(add_box_action, &QAction::triggered, this, &MainWindow::on_add_box);

    duplicate_box_action = edit_menu->addAction(tr("D&uplicate box region"));
    duplicate_box_action->setShortcut(QKeySequence(tr("Ctrl+D")));
    connect(duplicate_box_action, &QAction::triggered, this, &MainWindow::on_duplicate_box);

    edit_menu->addSeparator();
    add_geometry_action = edit_menu->addAction(tr("Add S&TL file..."));
    connect(add_geometry_action, &QAction::triggered, this, &MainWindow::on_add_geometry);

    edit_menu->addSeparator();
    add_fluid_material_action = edit_menu->addAction(tr("Add &fluid material"));
    connect(add_fluid_material_action, &QAction::triggered, this,
            [this] { on_add_material(MaterialType::fluid); });
    add_solid_material_action = edit_menu->addAction(tr("Add s&olid material"));
    connect(add_solid_material_action, &QAction::triggered, this,
            [this] { on_add_material(MaterialType::solid); });

    add_group_action = edit_menu->addAction(tr("Add &particle group"));
    connect(add_group_action, &QAction::triggered, this, &MainWindow::on_add_particle_group);

    edit_menu->addSeparator();
    add_source_action = edit_menu->addAction(tr("Add &volumetric source"));
    connect(add_source_action, &QAction::triggered, this, &MainWindow::on_add_source);

    edit_menu->addSeparator();
    // Its text says what it deletes: "Delete box region" or "Delete volumetric source"
    delete_box_action = edit_menu->addAction(tr("&Delete box region"));
    delete_box_action->setShortcut(QKeySequence::Delete);
    // Delete only acts in the project tree, so it never deletes a box while typing in a field
    delete_box_action->setShortcutContext(Qt::WidgetShortcut);
    connect(delete_box_action, &QAction::triggered, this, &MainWindow::on_delete_selected);

    QMenu *view_menu = menuBar()->addMenu(tr("&View"));
    QAction *reset_view_action = view_menu->addAction(tr("&Reset camera"));
    reset_view_action->setShortcut(QKeySequence(tr("Ctrl+R")));
    connect(reset_view_action, &QAction::triggered, this,
            [this]
            {
                post_processor->reset_camera();
                view->renderWindow()->Render();
            });
    view_menu->addSeparator();
    show_log_action = view_menu->addAction(tr("Session &Log"));
    QAction const *reset_layout_action = view_menu->addAction(tr("Reset &layout"));
    connect(reset_layout_action, &QAction::triggered, this, &MainWindow::reset_layout);
}

void MainWindow::reset_layout()
{
    resize(tree_width + settings_editor_width + view_width, window_height + log_panel_height);
    panels_splitter->setSizes({tree_width, settings_editor_width, view_width});
    main_splitter->setSizes({window_height, log_panel_height});
    show_log_action->setChecked(true);
}

void MainWindow::restore_layout()
{
    remember_layout = true;
    const QSettings settings(settings_organization, settings_application);
    restoreGeometry(settings.value(QStringLiteral("layout/window")).toByteArray());
    panels_splitter->restoreState(settings.value(QStringLiteral("layout/panels")).toByteArray());
    main_splitter->restoreState(settings.value(QStringLiteral("layout/main")).toByteArray());
    show_log_action->setChecked(
        settings.value(QStringLiteral("layout/session_log_shown"), true).toBool());
}

void MainWindow::save_layout() const
{
    QSettings settings(settings_organization, settings_application);
    settings.setValue(QStringLiteral("layout/window"), saveGeometry());
    settings.setValue(QStringLiteral("layout/panels"), panels_splitter->saveState());
    settings.setValue(QStringLiteral("layout/main"), main_splitter->saveState());
    settings.setValue(QStringLiteral("layout/session_log_shown"), show_log_action->isChecked());
}

QWidget *MainWindow::build_project_tree()
{
    tree = new QTreeWidget(this);
    tree->setColumnCount(1);
    tree->setHeaderLabels({tr("Project tree")});
    tree->header()->setSectionsClickable(false);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    // Ctrl+click adds or removes an item, Shift+click selects a range
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->addAction(delete_box_action);

    // One top-level item per top-level key of the configuration file, in the fixed order of
    // ParticlesPlaygroundConfiguration::top_level_keys(), the order the file is written in
    project_item = make_tree_item(nullptr, tr("Project"), TreeNode::project);
    regions_item = make_tree_item(nullptr, tr("Regions"), TreeNode::regions);
    geometries_item = make_tree_item(nullptr, tr("Geometries"), TreeNode::geometries);
    geometries_item->setToolTip(0, tr("geometries: right-click to add an STL file"));
    domain_item = make_tree_item(nullptr, tr("Domain"), TreeNode::domain);
    sources_item = make_tree_item(nullptr, tr("Sources"), TreeNode::sources);
    materials_item = make_tree_item(nullptr, tr("Materials"), TreeNode::materials);
    materials_item->setToolTip(0, tr("materials: right-click to add a fluid or solid material"));
    groups_item = make_tree_item(nullptr, tr("Particle Groups"), TreeNode::particle_groups);
    groups_item->setToolTip(0, tr("particle_groups: right-click to add a particle group"));
    global_settings_item =
        make_tree_item(nullptr, tr("Global Settings"), TreeNode::global_settings);
    global_settings_item->setToolTip(0, tr("global_settings"));
    solver_item = make_tree_item(nullptr, tr("Solver"), TreeNode::solver);
    solver_item->setToolTip(0, tr("solver"));
    particles_item = make_tree_item(nullptr, tr("Particles"), TreeNode::particles);
    particles_item->setToolTip(0, tr("particles: how the particles are drawn in the 3D view"));
    const std::map<std::string, QTreeWidgetItem *> item_of_key{
        {"project_name", project_item},  {"box_regions", regions_item},
        {"geometries", geometries_item}, {"domain", domain_item},
        {"materials", materials_item},   {"particle_groups", groups_item},
        {"sources", sources_item},       {"global_settings", global_settings_item},
        {"solver", solver_item},         {"particles", particles_item},
    };
    for (const std::string &key : ParticlesPlaygroundConfiguration::top_level_keys())
    {
        tree->addTopLevelItem(item_of_key.at(key)); // a key without an item is a bug: throws
    }
    project_item->setToolTip(0, tr("project_name"));
    regions_item->setToolTip(0, tr("box_regions: right-click to add a box region"));
    domain_item->setToolTip(0, tr("domain"));
    sources_item->setToolTip(0, tr("sources: right-click to add a volumetric source"));

    connect(tree, &QTreeWidget::currentItemChanged, this, &MainWindow::on_tree_selection_changed);
    connect(tree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::on_tree_selection_changed);
    connect(tree, &QTreeWidget::customContextMenuRequested, this,
            &MainWindow::on_tree_context_menu);
    return tree;
}

QWidget *MainWindow::build_settings_editor()
{
    auto *editor = new QGroupBox(tr("Settings Editor"), this);
    auto *layout = new QVBoxLayout(editor);

    settings_title = new QLabel(editor);
    QFont title_font = settings_title->font();
    title_font.setBold(true);
    settings_title->setFont(title_font);
    layout->addWidget(settings_title);

    settings_pages = new QStackedWidget(editor);
    empty_page = new QWidget(settings_pages);
    auto *empty_layout = new QVBoxLayout(empty_page);
    empty_layout->setContentsMargins(0, 0, 0, 0);
    empty_page_note = new QLabel(empty_page);
    empty_page_note->setWordWrap(true);
    empty_layout->addWidget(empty_page_note);
    empty_layout->addStretch(1);
    project_page = build_project_page();
    domain_page = build_domain_page();
    box_page = build_box_page();
    source_page = build_source_page();
    material_page = build_material_page();
    group_page = build_group_page();
    geometry_page = build_geometry_page();
    global_settings_page = build_global_settings_page();
    solver_page = build_solver_page();
    particles_page = build_particles_page();
    for (QWidget *page : {
             empty_page,
             project_page,
             domain_page,
             box_page,
             source_page,
             material_page,
             group_page,
             geometry_page,
             global_settings_page,
             solver_page,
             particles_page,
         })
    {
        settings_pages->addWidget(page);
    }
    layout->addWidget(settings_pages, 1);
    return editor;
}

QWidget *MainWindow::build_project_page()
{
    auto *form = new QFormLayout();
    project_name_edit = new QLineEdit();
    project_name_edit->setToolTip(tr("project_name in the configuration file"));
    form->addRow(tr("Name"), project_name_edit);
    connect(project_name_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_project_name_edited);
    return make_page(this, form, nullptr);
}

QWidget *MainWindow::build_domain_page()
{
    auto *simulation = new QFormLayout();
    domain_combo = new QComboBox();
    domain_combo->setToolTip(tr("domain > box_region in the configuration file"));
    simulation->addRow(tr("Box region"), domain_combo);
    auto *domain_help = new QLabel(tr("The region of space where the simulation happens. Choose "
                                      "one of the box regions, or (none)."));
    domain_help->setWordWrap(true);
    simulation->addRow(domain_help);

    auto *visualization = new QFormLayout();
    ruler_divisions_spin = new QSpinBox();
    ruler_divisions_spin->setRange(1, ParticlesPlaygroundConfiguration::max_ruler_divisions);
    ruler_divisions_spin->setKeyboardTracking(false); // apply on Enter, leaving, or an arrow
    ruler_divisions_spin->setToolTip(
        tr("domain > visualization_settings > ruler_divisions in the configuration file"));
    visualization->addRow(tr("Ruler divisions"), ruler_divisions_spin);
    auto *ruler_help = new QLabel(tr("The domain is always drawn in the 3D view, with a ruler "
                                     "along its edges from its lower corner, cut in this number "
                                     "of equal divisions."));
    ruler_help->setWordWrap(true);
    visualization->addRow(ruler_help);

    connect(domain_combo, &QComboBox::currentIndexChanged, this, &MainWindow::on_domain_chosen);
    connect(ruler_divisions_spin, &QSpinBox::valueChanged, this,
            &MainWindow::on_ruler_divisions_edited);
    return make_page(this, simulation, visualization);
}

QWidget *MainWindow::build_global_settings_page()
{
    // The gravity (x, y, z in a grid), then the other settings in a form, each followed by a
    // help line on the whole width
    auto *gravity_grid = new QGridLayout();
    gravity_grid->addWidget(new QLabel(tr("x")), 0, 1, Qt::AlignHCenter);
    gravity_grid->addWidget(new QLabel(tr("y")), 0, 2, Qt::AlignHCenter);
    gravity_grid->addWidget(new QLabel(tr("z")), 0, 3, Qt::AlignHCenter);
    gravity_grid->addWidget(new QLabel(tr("Gravity (m/s²)")), 1, 0);
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto column = static_cast<std::size_t>(axis);
        gravity_fields.at(column) = new MixedValueSpinBox();
        gravity_fields.at(column)->setToolTip(
            tr("global_settings > gravity in the configuration file"));
        gravity_grid->addWidget(gravity_fields.at(column), 1, axis + 1);
        connect(gravity_fields.at(column), &QDoubleSpinBox::valueChanged, this,
                [this, axis] { on_gravity_component_edited(axis); });
    }

    // One form for the whole page, the gravity grid as its first row. No help lines: the
    // settings are explained in the user manual.
    auto *form = new QFormLayout();
    form->addRow(gravity_grid);

    maximum_expected_velocity_edit = make_number_field(
        tr("global_settings > maximum_expected_velocity in the configuration file"));
    form->addRow(tr("Maximum Expected Velocity (m/s)"), maximum_expected_velocity_edit);

    kernel_type_combo = new QComboBox();
    kernel_type_combo->addItem(tr("Wendland"));
    kernel_type_combo->addItem(tr("Quintic"));
    kernel_type_combo->setToolTip(
        tr("global_settings > kernel_type in the configuration file (\"wendland\" or "
           "\"quintic\")"));
    form->addRow(tr("Kernel Type"), kernel_type_combo);

    connect(maximum_expected_velocity_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_maximum_expected_velocity_edited);
    // activated: only a choice of the user, never a change made while filling the page
    connect(kernel_type_combo, &QComboBox::activated, this, &MainWindow::on_kernel_type_chosen);
    return make_page(this, form, nullptr);
}

QWidget *MainWindow::build_solver_page()
{
    auto *form = new QFormLayout();
    simulation_time_edit =
        make_number_field(tr("solver > simulation_time in the configuration file"));
    form->addRow(tr("Simulation Time (s)"), simulation_time_edit);
    output_interval_edit =
        make_number_field(tr("solver > output_interval in the configuration file"));
    form->addRow(tr("Output Interval (s)"), output_interval_edit);
    run_mode_combo = new QComboBox();
    for (const RunMode mode : all_run_modes)
    {
        run_mode_combo->addItem(mode == RunMode::gpu ? tr("GPU") : tr("CPU"));
    }
    run_mode_combo->setToolTip(
        tr(R"(solver > run_mode in the configuration file ("gpu" or "cpu"))"));
    form->addRow(tr("Run Mode"), run_mode_combo);

    initialize_button = new QPushButton(tr("Initialize Simulation"));
    initialize_button->setToolTip(
        tr("Creates the particles of the volumetric sources, writes them to "
           "<project_name>/outputs/output0.h5 next to the configuration file, and shows them "
           "read back from that file"));
    auto *button_row = new QHBoxLayout();
    button_row->addWidget(initialize_button);
    start_simulation_button = new QPushButton(tr("Start Simulation"));
    start_simulation_button->setToolTip(
        tr("Runs the simulation from the initial data written by Initialize Simulation, until "
           "the simulation time, writing an output at every output interval"));
    button_row->addWidget(start_simulation_button);
    button_row->addStretch();
    form->addRow(button_row);

    connect(initialize_button, &QPushButton::clicked, this, &MainWindow::on_initialize_simulation);
    connect(start_simulation_button, &QPushButton::clicked, this, &MainWindow::on_start_simulation);
    connect(simulation_time_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_simulation_time_edited);
    connect(output_interval_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_output_interval_edited);
    // activated: only a choice of the user, never a change made while filling the page
    connect(run_mode_combo, &QComboBox::activated, this, &MainWindow::on_run_mode_chosen);
    return make_page(this, form, nullptr);
}

QWidget *MainWindow::build_particles_page()
{
    auto *visualization = new QFormLayout();
    particles_opacity_spin = new QDoubleSpinBox();
    particles_opacity_spin->setRange(0.0, 1.0);
    particles_opacity_spin->setSingleStep(0.1);
    particles_opacity_spin->setDecimals(2);
    particles_opacity_spin->setKeyboardTracking(false); // apply on Enter, leaving, or an arrow
    particles_opacity_spin->setToolTip(
        tr("particles > visualization_settings > opacity in the configuration file (0 "
           "invisible, 1 opaque)"));
    visualization->addRow(tr("Opacity"), particles_opacity_spin);

    // Solid color, then every quantity saved on disk (a vector as its magnitude and x, y, z)
    particles_color_combo = new QComboBox();
    for (const ParticleColoring &option : coloring_options())
    {
        particles_color_combo->addItem(
            option.quantity.has_value() ? to_qstring(coloring_label(option)) : tr("Solid color"));
    }
    particles_color_combo->setToolTip(
        tr("particles > visualization_settings > color_by and color_component in the "
           "configuration file"));
    visualization->addRow(tr("Color by"), particles_color_combo);

    connect(particles_opacity_spin, &QDoubleSpinBox::valueChanged, this,
            &MainWindow::on_particles_opacity_edited);
    // activated: only a choice of the user, never a change made while filling the page
    connect(particles_color_combo, &QComboBox::activated, this,
            &MainWindow::on_particles_color_chosen);
    return make_page(this, nullptr, visualization);
}

QWidget *MainWindow::build_box_page()
{
    auto *grid = new QGridLayout();

    grid->addWidget(new QLabel(tr("Name")), 0, 0);
    box_name_edit = new QLineEdit();
    grid->addWidget(box_name_edit, 0, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Defined by")), 1, 0);
    center_mode_button = new QRadioButton(tr("Center and dimensions"));
    limits_mode_button = new QRadioButton(tr("Lower and upper limits"));
    grid->addWidget(center_mode_button, 1, 1, 1, 3);
    grid->addWidget(limits_mode_button, 2, 1, 1, 3);

    grid->addWidget(new QLabel(tr("x")), 3, 1, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("y")), 3, 2, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("z")), 3, 3, Qt::AlignHCenter);

    first_vector_label = new QLabel();
    second_vector_label = new QLabel();
    grid->addWidget(first_vector_label, 4, 0);
    grid->addWidget(second_vector_label, 5, 0);
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto column = static_cast<std::size_t>(axis);
        first_vector.at(column) = new MixedValueSpinBox();
        second_vector.at(column) = new MixedValueSpinBox();
        first_vector.at(column)->set_on_step_while_mixed(
            [this, axis](double delta) { on_box_component_shifted(0, axis, delta); });
        second_vector.at(column)->set_on_step_while_mixed(
            [this, axis](double delta) { on_box_component_shifted(1, axis, delta); });
        grid->addWidget(first_vector.at(column), 4, axis + 1);
        grid->addWidget(second_vector.at(column), 5, axis + 1);
        connect(first_vector.at(column), &QDoubleSpinBox::valueChanged, this,
                [this, axis] { on_box_component_edited(0, axis); });
        connect(second_vector.at(column), &QDoubleSpinBox::valueChanged, this,
                [this, axis] { on_box_component_edited(1, axis); });
    }

    connect(box_name_edit, &QLineEdit::editingFinished, this, &MainWindow::on_box_name_edited);
    // clicked: only a click of the user, never a change made while filling the page
    connect(center_mode_button, &QRadioButton::clicked, this,
            [this] { on_box_mode_clicked(BoxDefinitionMode::center_and_dimensions); });
    connect(limits_mode_button, &QRadioButton::clicked, this,
            [this] { on_box_mode_clicked(BoxDefinitionMode::lower_and_upper_limits); });
    return make_page(this, grid, nullptr);
}

QWidget *MainWindow::build_source_page()
{
    auto *grid = new QGridLayout();

    grid->addWidget(new QLabel(tr("Name")), 0, 0);
    source_name_edit = new QLineEdit();
    source_name_edit->setToolTip(tr("name in the configuration file"));
    grid->addWidget(source_name_edit, 0, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Particle group")), 1, 0);
    source_group_combo = new QComboBox();
    source_group_combo->setToolTip(
        tr("particle_group in the configuration file: the particles this source creates"));
    grid->addWidget(source_group_combo, 1, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Box region")), 2, 0);
    source_box_combo = new QComboBox();
    source_box_combo->setToolTip(tr("box_region in the configuration file"));
    grid->addWidget(source_box_combo, 2, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Seed point")), 3, 0);
    seed_center_button = new QRadioButton(tr("Center of the box region"));
    seed_custom_button = new QRadioButton(tr("Custom point"));
    grid->addWidget(seed_center_button, 3, 1, 1, 3);
    grid->addWidget(seed_custom_button, 4, 1, 1, 3);

    grid->addWidget(new QLabel(tr("x")), 5, 1, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("y")), 5, 2, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("z")), 5, 3, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("Point")), 6, 0);
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto column = static_cast<std::size_t>(axis);
        seed_point.at(column) = new MixedValueSpinBox();
        seed_point.at(column)->set_on_step_while_mixed([this, axis](double delta)
                                                       { on_seed_component_shifted(axis, delta); });
        seed_point.at(column)->setToolTip(tr("seed_point in the configuration file"));
        grid->addWidget(seed_point.at(column), 6, axis + 1);
        connect(seed_point.at(column), &QDoubleSpinBox::valueChanged, this,
                [this, axis] { on_seed_component_edited(axis); });
    }
    auto *help = new QLabel(tr("The seed point must be inside the box region. With \"Center of "
                               "the box region\" it follows the box when the box moves."));
    help->setWordWrap(true);
    grid->addWidget(help, 7, 0, 1, 4);

    connect(source_name_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_source_name_edited);
    // activated: only a choice of the user (also choosing the box shown, to set it in all)
    connect(source_box_combo, &QComboBox::activated, this, &MainWindow::on_source_box_chosen);
    connect(source_group_combo, &QComboBox::activated, this, &MainWindow::on_source_group_chosen);
    connect(seed_center_button, &QRadioButton::clicked, this,
            [this] { on_seed_mode_clicked(SeedPointMode::center); });
    connect(seed_custom_button, &QRadioButton::clicked, this,
            [this] { on_seed_mode_clicked(SeedPointMode::custom); });
    return make_page(this, grid, nullptr);
}

QWidget *MainWindow::build_material_page()
{
    auto *form = new QFormLayout();
    material_name_edit = new QLineEdit();
    material_name_edit->setToolTip(tr("name in the configuration file"));
    form->addRow(tr("Name"), material_name_edit);

    density_edit = make_number_field(tr("density in the configuration file: the density at "
                                        "rest, in kg/m3"));
    form->addRow(tr("Density (kg/m³)"), density_edit);
    viscosity_edit = make_number_field(tr("viscosity in the configuration file: the dynamic "
                                          "viscosity of a fluid, in Pa s"));
    form->addRow(tr("Viscosity (Pa·s)"), viscosity_edit);

    auto *help = new QLabel(tr("Values in SI units; numbers like 1e-3 are accepted."));
    help->setWordWrap(true);
    form->addRow(help);
    material_form = form;

    connect(material_name_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_material_name_edited);
    connect(density_edit, &QLineEdit::editingFinished, this,
            [this] { on_material_property_edited(MaterialProperty::density, density_edit); });
    connect(viscosity_edit, &QLineEdit::editingFinished, this,
            [this] { on_material_property_edited(MaterialProperty::viscosity, viscosity_edit); });
    return make_page(this, form, nullptr);
}

QWidget *MainWindow::build_group_page()
{
    auto *form = new QFormLayout();
    group_name_edit = new QLineEdit();
    group_name_edit->setToolTip(tr("name in the configuration file"));
    form->addRow(tr("Name"), group_name_edit);

    group_size_edit = make_number_field(
        tr("size in the configuration file: the size of the particles (their initial spacing), "
           "in m"));
    form->addRow(tr("Size (m)"), group_size_edit);
    group_kernel_factor_edit = make_number_field(
        tr("kernel_factor in the configuration file: smoothing length / size (typically 1.2 to "
           "2)"));
    form->addRow(tr("Kernel factor"), group_kernel_factor_edit);
    group_smoothing_length = new QLabel();
    group_smoothing_length->setToolTip(tr("kernel factor x size"));
    form->addRow(tr("Smoothing length"), group_smoothing_length);

    group_material_combo = new QComboBox();
    group_material_combo->setToolTip(tr("material in the configuration file"));
    form->addRow(tr("Material"), group_material_combo);

    auto *help = new QLabel(tr("The particles of this group have this size and this material. "
                               "Numbers like 1e-3 are accepted."));
    help->setWordWrap(true);
    form->addRow(help);

    connect(group_name_edit, &QLineEdit::editingFinished, this, &MainWindow::on_group_name_edited);
    connect(group_size_edit, &QLineEdit::editingFinished, this,
            [this] { on_group_property_edited(ParticleGroupProperty::size, group_size_edit); });
    connect(group_kernel_factor_edit, &QLineEdit::editingFinished, this,
            [this]
            {
                on_group_property_edited(ParticleGroupProperty::kernel_factor,
                                         group_kernel_factor_edit);
            });
    connect(group_material_combo, &QComboBox::activated, this,
            &MainWindow::on_group_material_chosen);
    return make_page(this, form, nullptr);
}

QWidget *MainWindow::build_geometry_page()
{
    auto *form = new QFormLayout();
    geometry_name_edit = new QLineEdit();
    geometry_name_edit->setToolTip(tr("name in the configuration file"));
    form->addRow(tr("Name"), geometry_name_edit);

    geometry_file_edit = new QLineEdit();
    geometry_file_edit->setToolTip(tr("file in the configuration file: the STL file, relative to "
                                      "the folder of the configuration file or absolute"));
    geometry_browse_button = new QPushButton(tr("Browse..."));
    auto *file_row = new QHBoxLayout();
    file_row->addWidget(geometry_file_edit, 1);
    file_row->addWidget(geometry_browse_button);
    form->addRow(tr("STL file"), file_row);

    geometry_edge_size_edit = make_number_field(
        tr("maximum_edge_size in the configuration file: the longest edge the triangles of the "
           "simulation can have, in m. Longer edges are subdivided; at most the largest edge of "
           "the STL file (triangles are never merged)"));
    form->addRow(tr("Maximum edge size (m)"), geometry_edge_size_edit);

    geometry_information = new QLabel();
    geometry_information->setWordWrap(true);
    form->addRow(geometry_information);

    connect(geometry_name_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_geometry_name_edited);
    connect(geometry_file_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_geometry_file_edited);
    connect(geometry_browse_button, &QPushButton::clicked, this, &MainWindow::on_geometry_browse);
    connect(geometry_edge_size_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_geometry_edge_size_edited);
    return make_page(this, form, nullptr);
}

// --- files -------------------------------------------------------------------------

void MainWindow::new_file()
{
    if (!confirm_discard_changes())
    {
        return;
    }
    document.new_document();
    post_processor->clear_particles();
    refresh_outputs(std::nullopt);
    refresh(CameraUpdate::reset, {TreeNode::project});
    regions_item->setExpanded(true);
    geometries_item->setExpanded(true);
    sources_item->setExpanded(true);
    materials_item->setExpanded(true);
    groups_item->setExpanded(true);
    show_status(tr("New configuration."));
    session_log.event("New configuration (untitled)");
}

bool MainWindow::open_file(const QString &path)
{
    ConfigurationReadReport report;
    // The full path, so the session log and the title say exactly which file it is
    const QString full_path = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    try
    {
        document.open(to_path(full_path), report);
    }
    catch (const std::exception &error)
    {
        session_log.file_opened(report); // step by step, up to the error
        QMessageBox::warning(this, tr("Could not open the configuration file"),
                             tr("%1\n\n%2\n\nThe Session Log shows the details.")
                                 .arg(path, to_qstring(error.what())));
        return false;
    }
    session_log.file_opened(report);
    post_processor->clear_particles();
    refresh(CameraUpdate::reset, {TreeNode::project});
    // Results of an earlier session are listed, and the first output is shown
    refresh_outputs(std::nullopt);
    show_output(0);
    regions_item->setExpanded(true);
    geometries_item->setExpanded(true);
    sources_item->setExpanded(true);
    materials_item->setExpanded(true);
    groups_item->setExpanded(true);
    if (document.get_added_defaults().empty())
    {
        show_status(tr("Opened %1").arg(path));
    }
    else
    {
        // Kept on the status bar until the next message: the file changes when it is saved
        QStringList added;
        for (const std::string &line : document.get_added_defaults())
        {
            added.append(to_qstring(line));
        }
        statusBar()->setStyleSheet(QString());
        statusBar()->showMessage(tr("Opened %1. Missing visualization settings were added with "
                                    "default values: %2. Save to write them into the file.")
                                     .arg(path, added.join(QStringLiteral("; "))));
    }
    return true;
}

void MainWindow::open_with_dialog()
{
    if (!confirm_discard_changes())
    {
        return;
    }
    const QString path =
        QFileDialog::getOpenFileName(this, tr("Open configuration file"), QString(),
                                     tr("Configuration files (*.json);;All files (*)"));
    if (!path.isEmpty())
    {
        open_file(path);
    }
}

bool MainWindow::save()
{
    if (!document.has_file())
    {
        return save_as();
    }
    try
    {
        document.save();
    }
    catch (const std::exception &error)
    {
        session_log.event(std::string("Could not save: ") + error.what());
        QMessageBox::warning(this, tr("Could not save the configuration file"),
                             to_qstring(error.what()));
        return false;
    }
    store_geometries();
    update_title();
    show_status(tr("Saved %1").arg(to_qstring(document.get_file_path())));
    session_log.event("Saved " + document.get_file_path().string());
    return true;
}

bool MainWindow::save_as()
{
    const QString suggested =
        document.has_file()
            ? to_qstring(document.get_file_path())
            : to_qstring(document.get_configuration().get_project_name()) + QStringLiteral(".json");
    QString path = QFileDialog::getSaveFileName(this, tr("Save configuration file"), suggested,
                                                tr("Configuration files (*.json)"));
    if (path.isEmpty())
    {
        return false;
    }
    if (QFileInfo(path).suffix().isEmpty())
    {
        path += QStringLiteral(".json");
    }
    try
    {
        document.save_as(to_path(path));
    }
    catch (const std::exception &error)
    {
        session_log.event(std::string("Could not save: ") + error.what());
        QMessageBox::warning(this, tr("Could not save the configuration file"),
                             to_qstring(error.what()));
        return false;
    }
    // the STL paths are written for the new folder
    refresh(CameraUpdate::keep, lead_selection());
    store_geometries();
    show_status(tr("Saved %1").arg(path));
    session_log.event("Saved as " + document.get_file_path().string());
    return true;
}

bool MainWindow::confirm_discard_changes()
{
    if (!document.is_modified())
    {
        return true;
    }
    const auto answer = QMessageBox::question(
        this, tr("Unsaved changes"),
        tr("%1 has unsaved changes. Save them?").arg(to_qstring(document.display_name())),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save)
    {
        return save();
    }
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (confirm_discard_changes())
    {
        if (remember_layout)
        {
            save_layout();
        }
        session_log.event("Session ended");
        event->accept();
    }
    else
    {
        event->ignore();
    }
}

// --- showing the document --------------------------------------------------------------

void MainWindow::refresh(CameraUpdate camera, TreeSelection selection,
                         const std::vector<TreeSelection> &also_selected)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const auto &boxes = configuration.get_box_regions();
    if (selection.node == TreeNode::box && selection.index >= boxes.size())
    {
        selection = boxes.empty() ? TreeSelection{TreeNode::regions}
                                  : TreeSelection{TreeNode::box, boxes.size() - 1};
    }
    const auto &sources = configuration.get_volumetric_sources();
    if (selection.node == TreeNode::source && selection.index >= sources.size())
    {
        selection = sources.empty() ? TreeSelection{TreeNode::sources}
                                    : TreeSelection{TreeNode::source, sources.size() - 1};
    }
    const auto &fluids = configuration.get_materials(MaterialType::fluid);
    const auto &solids = configuration.get_materials(MaterialType::solid);
    const auto &groups = configuration.get_particle_groups();
    if (selection.node == TreeNode::particle_group && selection.index >= groups.size())
    {
        selection = groups.empty() ? TreeSelection{TreeNode::particle_groups}
                                   : TreeSelection{TreeNode::particle_group, groups.size() - 1};
    }
    for (const auto &[node, list] : {
             std::make_pair(TreeNode::fluid_material, &fluids),
             std::make_pair(TreeNode::solid_material, &solids),
         })
    {
        if (selection.node == node && selection.index >= list->size())
        {
            selection = list->empty() ? TreeSelection{TreeNode::materials}
                                      : TreeSelection{node, list->size() - 1};
        }
    }

    const auto &geometries = configuration.get_geometries();
    if (selection.node == TreeNode::geometry && selection.index >= geometries.size())
    {
        selection = geometries.empty() ? TreeSelection{TreeNode::geometries}
                                       : TreeSelection{TreeNode::geometry, geometries.size() - 1};
    }

    refreshing = true;
    // The top-level items stay (so Regions keeps its expanded or collapsed state); the box
    // regions are rebuilt.
    qDeleteAll(regions_item->takeChildren());
    for (std::size_t index = 0; index < boxes.size(); ++index)
    {
        const std::string &name = boxes.at(index).get_name();
        const bool is_domain = name == configuration.get_domain_name();
        make_tree_item(regions_item, to_qstring(name) + (is_domain ? tr("  (domain)") : QString()),
                       TreeNode::box, index);
    }
    // The fluid materials, then the solid materials
    qDeleteAll(materials_item->takeChildren());
    for (std::size_t index = 0; index < fluids.size(); ++index)
    {
        make_tree_item(materials_item, to_qstring(fluids.at(index).get_name()) + tr("  (fluid)"),
                       TreeNode::fluid_material, index);
    }
    for (std::size_t index = 0; index < solids.size(); ++index)
    {
        make_tree_item(materials_item, to_qstring(solids.at(index).get_name()) + tr("  (solid)"),
                       TreeNode::solid_material, index);
    }
    qDeleteAll(geometries_item->takeChildren());
    for (std::size_t index = 0; index < geometries.size(); ++index)
    {
        make_tree_item(geometries_item, to_qstring(geometries.at(index).get_name()),
                       TreeNode::geometry, index);
    }
    qDeleteAll(groups_item->takeChildren());
    for (std::size_t index = 0; index < groups.size(); ++index)
    {
        make_tree_item(groups_item, to_qstring(groups.at(index).get_name()),
                       TreeNode::particle_group, index);
    }
    qDeleteAll(sources_item->takeChildren());
    for (std::size_t index = 0; index < sources.size(); ++index)
    {
        make_tree_item(sources_item, to_qstring(sources.at(index).get_name()), TreeNode::source,
                       index);
    }
    tree->setCurrentItem(tree_item(selection)); // selects this item only
    for (const TreeSelection &other : also_selected)
    {
        QTreeWidgetItem *item = tree_item(other);
        if (item != nullptr)
        {
            item->setSelected(true);
        }
    }
    refreshing = false;

    // The view first: it reads the STL files, which the Settings Editor tells about
    post_processor->set_geometry_folder(document.get_folder());
    post_processor->set_configuration(configuration, camera);
    report_geometries();
    refresh_settings_editor();
    show_selection_in_3d(selected_items());
    update_title();
    update_actions();
}

void MainWindow::refresh_settings_editor()
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const std::vector<TreeSelection> items = selected_items();
    const TreeSelection selection = lead_selection();

    refreshing = true;
    empty_page_note->clear();
    const bool one_kind =
        std::all_of(items.begin(), items.end(), [&selection](const TreeSelection &item)
                    { return item.node == selection.node; });
    if (items.size() > 1 && !one_kind)
    {
        // Items of different kinds have no settings in common: nothing to edit together
        settings_title->setText(tr("%1 items selected").arg(items.size()));
        empty_page_note->setText(
            tr("These items are of different kinds. Select items of one kind (only box regions, "
               "or only volumetric sources) to edit them together. All of them are shown in the "
               "3D view."));
        settings_pages->setCurrentWidget(empty_page);
        refreshing = false;
        return;
    }
    const QString count = items.size() > 1 ? tr(" (%1 selected)").arg(items.size()) : QString();
    switch (selection.node)
    {
    case TreeNode::project:
        settings_title->setText(tr("Project"));
        project_name_edit->setText(to_qstring(configuration.get_project_name()));
        settings_pages->setCurrentWidget(project_page);
        break;
    case TreeNode::domain:
    {
        settings_title->setText(tr("Domain"));
        domain_combo->clear();
        domain_combo->addItem(tr("(none)"));
        for (const PlaygroundSmartBoxDefinition &box : configuration.get_box_regions())
        {
            domain_combo->addItem(to_qstring(box.get_name()));
        }
        const auto domain_index = configuration.find_box_region(configuration.get_domain_name());
        domain_combo->setCurrentIndex(domain_index.has_value() ? static_cast<int>(*domain_index) + 1
                                                               : 0);
        ruler_divisions_spin->setValue(configuration.get_domain_ruler_divisions());
        ruler_divisions_spin->setEnabled(configuration.has_domain()); // no domain, no ruler
        settings_pages->setCurrentWidget(domain_page);
        break;
    }
    case TreeNode::global_settings:
    {
        settings_title->setText(tr("Global Settings"));
        show_vectors(gravity_fields, {configuration.get_gravity()});
        show_numbers(maximum_expected_velocity_edit,
                     {configuration.get_maximum_expected_velocity()});
        const auto kernel = std::find(all_kernel_types.begin(), all_kernel_types.end(),
                                      configuration.get_kernel_type());
        kernel_type_combo->setCurrentIndex(
            static_cast<int>(std::distance(all_kernel_types.begin(), kernel)));
        settings_pages->setCurrentWidget(global_settings_page);
        break;
    }
    case TreeNode::solver:
        settings_title->setText(tr("Solver"));
        show_numbers(simulation_time_edit, {configuration.get_simulation_time()});
        show_numbers(output_interval_edit, {configuration.get_output_interval()});
        {
            const auto mode =
                std::find(all_run_modes.begin(), all_run_modes.end(), configuration.get_run_mode());
            run_mode_combo->setCurrentIndex(
                static_cast<int>(std::distance(all_run_modes.begin(), mode)));
        }
        settings_pages->setCurrentWidget(solver_page);
        break;
    case TreeNode::particles:
        settings_title->setText(tr("Particles"));
        particles_opacity_spin->setValue(configuration.get_particles_opacity());
        {
            const std::vector<ParticleColoring> options = coloring_options();
            const auto chosen =
                std::find(options.begin(), options.end(), configuration.get_particles_coloring());
            particles_color_combo->setCurrentIndex(
                chosen == options.end() ? 0
                                        : static_cast<int>(std::distance(options.begin(), chosen)));
        }
        settings_pages->setCurrentWidget(particles_page);
        break;
    case TreeNode::box:
        settings_title->setText((items.size() > 1 ? tr("Box regions") : tr("Box region")) + count);
        refresh_box_page(selected_indices(TreeNode::box), selection.index);
        settings_pages->setCurrentWidget(box_page);
        break;
    case TreeNode::source:
        settings_title->setText(
            (items.size() > 1 ? tr("Volumetric sources") : tr("Volumetric source")) + count);
        refresh_source_page(selected_indices(TreeNode::source), selection.index);
        settings_pages->setCurrentWidget(source_page);
        break;
    case TreeNode::fluid_material:
    case TreeNode::solid_material:
    {
        const MaterialType type =
            selection.node == TreeNode::fluid_material ? MaterialType::fluid : MaterialType::solid;
        QString title = items.size() > 1 ? tr("Fluid materials") : tr("Fluid material");
        if (type == MaterialType::solid)
        {
            title = items.size() > 1 ? tr("Solid materials") : tr("Solid material");
        }
        settings_title->setText(title + count);
        refresh_material_page(type, selected_indices(selection.node), selection.index);
        settings_pages->setCurrentWidget(material_page);
        break;
    }
    case TreeNode::particle_group:
        settings_title->setText((items.size() > 1 ? tr("Particle groups") : tr("Particle group")) +
                                count);
        refresh_group_page(selected_indices(TreeNode::particle_group), selection.index);
        settings_pages->setCurrentWidget(group_page);
        break;
    case TreeNode::geometry:
        settings_title->setText((items.size() > 1 ? tr("Geometries") : tr("Geometry")) + count);
        refresh_geometry_page(selected_indices(TreeNode::geometry), selection.index);
        settings_pages->setCurrentWidget(geometry_page);
        break;
    case TreeNode::regions:
    case TreeNode::geometries:
    case TreeNode::sources:
    case TreeNode::materials:
    case TreeNode::particle_groups:
    case TreeNode::none:
        // Regions and Sources have no settings of their own: their entries are their children
        settings_title->clear();
        settings_pages->setCurrentWidget(empty_page);
        break;
    }
    refreshing = false;
}

void MainWindow::refresh_geometry_page(const std::vector<std::size_t> &geometries, std::size_t lead)
{
    const auto &all = document.get_configuration().get_geometries();
    const bool one = geometries.size() <= 1;
    const GeometryDefinition &geometry = all.at(lead);
    // Names are unique and each has its own file: they are edited one at a time
    geometry_name_edit->setEnabled(one);
    geometry_file_edit->setEnabled(one);
    geometry_browse_button->setEnabled(one);
    geometry_name_edit->setText(one ? to_qstring(geometry.get_name()) : tr("(several)"));
    geometry_file_edit->setText(one ? to_qstring(geometry.get_file()) : tr("(several)"));
    geometry_information->setStyleSheet(QString());
    geometry_information->clear();
    const auto &views = post_processor->get_geometries();
    // The size of each geometry: without one in the configuration, the largest edge of its file
    std::vector<Real> sizes;
    for (const std::size_t index : geometries)
    {
        if (index < views.size())
        {
            const GeometryView &shown = views[index];
            sizes.push_back(shown.maximum_edge_size.value_or(shown.original_maximum_edge));
        }
    }
    show_numbers(geometry_edge_size_edit, sizes);
    if (one && lead < views.size())
    {
        const GeometryView &shown = views[lead];
        if (shown.error.empty())
        {
            QString text = tr("STL file: %1 triangles, largest edge %2 m\nSimulation: %3 triangles")
                               .arg(shown.original_count)
                               .arg(shown.original_maximum_edge, 0, 'g', 12)
                               .arg(shown.triangles.size());
            if (!shown.warning.empty())
            {
                geometry_information->setStyleSheet(QStringLiteral("color: red"));
                text += QStringLiteral("\n") + to_qstring(shown.warning);
            }
            geometry_information->setText(text);
        }
        else
        {
            geometry_information->setStyleSheet(QStringLiteral("color: red"));
            geometry_information->setText(to_qstring(shown.error));
        }
    }
}

void MainWindow::report_geometries()
{
    std::vector<std::string> lines;
    for (const GeometryView &shown : post_processor->get_geometries())
    {
        std::string what = shown.error;
        if (shown.error.empty())
        {
            what = std::to_string(shown.original_count) + " triangles from " +
                   shown.path.u8string() + ", " + std::to_string(shown.triangles.size()) +
                   " in the simulation";
            if (!shown.warning.empty())
            {
                what += " (" + shown.warning + ")";
            }
        }
        lines.push_back("Geometry \"" + shown.name + "\": " + what);
    }
    // Only what is new, so editing other things does not repeat them
    for (const std::string &line : lines)
    {
        if (std::find(reported_geometries.begin(), reported_geometries.end(), line) ==
            reported_geometries.end())
        {
            session_log.event(line);
        }
    }
    reported_geometries = std::move(lines);
}

void MainWindow::refresh_box_page(const std::vector<std::size_t> &boxes, std::size_t lead)
{
    const auto &all_boxes = document.get_configuration().get_box_regions();
    const PlaygroundSmartBoxDefinition &lead_box = all_boxes.at(lead);
    const bool several = boxes.size() > 1;

    // A name is for one box only: names must be different
    box_name_edit->setText(several ? QString() : to_qstring(lead_box.get_name()));
    box_name_edit->setPlaceholderText(several ? tr("(each box keeps its name)") : QString());
    box_name_edit->setEnabled(!several);

    std::optional<bool> center_mode;
    const auto mode = lead_box.get_definition_mode();
    if (std::all_of(boxes.begin(), boxes.end(),
                    [&](std::size_t i) { return all_boxes.at(i).get_definition_mode() == mode; }))
    {
        center_mode = mode == BoxDefinitionMode::center_and_dimensions;
    }
    show_choice(center_mode_button, limits_mode_button, center_mode);

    // The rows are shown the way the lead box is defined; for each box they are worked out
    std::vector<Real3> first;
    std::vector<Real3> second;
    const bool by_center = mode == BoxDefinitionMode::center_and_dimensions;
    for (const std::size_t index : boxes)
    {
        const PlaygroundSmartBoxDefinition &box = all_boxes.at(index);
        first.push_back(by_center ? box.get_box_center() : box.get_box_lower_bounds());
        second.push_back(by_center ? box.get_box_dimensions() : box.get_box_upper_bounds());
    }
    first_vector_label->setText(by_center ? tr("Center") : tr("Lower limit"));
    second_vector_label->setText(by_center ? tr("Dimensions") : tr("Upper limit"));
    show_vectors(first_vector, first);
    show_vectors(second_vector, second);
}

void MainWindow::refresh_source_page(const std::vector<std::size_t> &sources, std::size_t lead)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const auto &all_sources = configuration.get_volumetric_sources();
    const VolumetricSource &lead_source = all_sources.at(lead);
    const bool several = sources.size() > 1;

    source_name_edit->setText(several ? QString() : to_qstring(lead_source.get_name()));
    source_name_edit->setPlaceholderText(several ? tr("(each source keeps its name)") : QString());
    source_name_edit->setEnabled(!several);

    source_group_combo->clear();
    for (const ParticleGroupDefinition &group : configuration.get_particle_groups())
    {
        source_group_combo->addItem(to_qstring(group.get_name()));
    }
    const bool same_group = std::all_of(
        sources.begin(), sources.end(), [&](std::size_t i)
        { return all_sources.at(i).get_particle_group() == lead_source.get_particle_group(); });
    if (same_group)
    {
        source_group_combo->setCurrentText(to_qstring(lead_source.get_particle_group()));
    }
    else
    {
        source_group_combo->setCurrentIndex(-1); // blank: the sources have different groups
    }

    source_box_combo->clear();
    for (const PlaygroundSmartBoxDefinition &box : configuration.get_box_regions())
    {
        source_box_combo->addItem(to_qstring(box.get_name()));
    }
    const bool same_box =
        std::all_of(sources.begin(), sources.end(), [&](std::size_t i)
                    { return all_sources.at(i).get_box_region() == lead_source.get_box_region(); });
    if (same_box)
    {
        source_box_combo->setCurrentText(to_qstring(lead_source.get_box_region()));
    }
    else
    {
        source_box_combo->setCurrentIndex(-1); // blank: the sources are in different boxes
    }

    const auto mode = lead_source.get_seed_point_mode();
    std::optional<bool> center;
    if (std::all_of(sources.begin(), sources.end(),
                    [&](std::size_t i) { return all_sources.at(i).get_seed_point_mode() == mode; }))
    {
        center = mode == SeedPointMode::center;
    }
    show_choice(seed_center_button, seed_custom_button, center);

    // The points in use: the center of the box (grayed, it follows the box) or the custom point
    std::vector<Real3> points;
    points.reserve(sources.size());
    for (const std::size_t index : sources)
    {
        points.push_back(configuration.get_seed_point(index));
    }
    show_vectors(seed_point, points);
    const bool any_custom = !center.has_value() || !*center;
    for (MixedValueSpinBox *spin_box : seed_point)
    {
        spin_box->setEnabled(any_custom);
    }
}

void MainWindow::refresh_material_page(MaterialType type, const std::vector<std::size_t> &materials,
                                       std::size_t lead)
{
    const auto &all = document.get_configuration().get_materials(type);
    const bool several = materials.size() > 1;
    material_name_edit->setText(several ? QString() : to_qstring(all.at(lead).get_name()));
    material_name_edit->setPlaceholderText(several ? tr("(each material keeps its name)")
                                                   : QString());
    material_name_edit->setEnabled(!several);
    material_name_edit->setModified(false);

    const auto values = [&](const std::function<Real(const MaterialDefinition &)> &get)
    {
        std::vector<Real> result;
        result.reserve(materials.size());
        for (const std::size_t index : materials)
        {
            result.push_back(get(all.at(index)));
        }
        return result;
    };
    show_numbers(density_edit, values([](const MaterialDefinition &m) { return m.get_density(); }));
    // A solid has no viscosity: its row is hidden
    material_form->setRowVisible(viscosity_edit, type == MaterialType::fluid);
    if (type == MaterialType::fluid)
    {
        show_numbers(viscosity_edit,
                     values([](const MaterialDefinition &m) { return m.get_viscosity(); }));
    }
}

void MainWindow::refresh_group_page(const std::vector<std::size_t> &groups, std::size_t lead)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const auto &all = configuration.get_particle_groups();
    const bool several = groups.size() > 1;
    group_name_edit->setText(several ? QString() : to_qstring(all.at(lead).get_name()));
    group_name_edit->setPlaceholderText(several ? tr("(each group keeps its name)") : QString());
    group_name_edit->setEnabled(!several);
    group_name_edit->setModified(false);

    std::vector<Real> sizes;
    std::vector<Real> factors;
    std::vector<Real> lengths;
    for (const std::size_t index : groups)
    {
        sizes.push_back(all.at(index).get_size());
        factors.push_back(all.at(index).get_kernel_factor());
        lengths.push_back(all.at(index).get_smoothing_length());
    }
    show_numbers(group_size_edit, sizes);
    show_numbers(group_kernel_factor_edit, factors);
    const bool same_length = std::all_of(lengths.begin(), lengths.end(),
                                         [&lengths](Real l) { return l == lengths.front(); });
    group_smoothing_length->setText(same_length && !lengths.empty()
                                        ? tr("%1 m").arg(QString::number(lengths.front(), 'g', 6))
                                        : tr("(several)"));

    // The materials: the fluids, then the solids; the item data is the name
    group_material_combo->clear();
    for (const MaterialType type : {MaterialType::fluid, MaterialType::solid})
    {
        for (const MaterialDefinition &material : configuration.get_materials(type))
        {
            group_material_combo->addItem(
                to_qstring(material.get_name()) +
                    (type == MaterialType::fluid ? tr("  (fluid)") : tr("  (solid)")),
                to_qstring(material.get_name()));
        }
    }
    const std::string &lead_material = all.at(lead).get_material();
    const bool same_material = std::all_of(groups.begin(), groups.end(), [&](std::size_t i)
                                           { return all.at(i).get_material() == lead_material; });
    group_material_combo->setCurrentIndex(
        same_material ? group_material_combo->findData(to_qstring(lead_material)) : -1);
}

void MainWindow::show_selection_in_3d(const std::vector<TreeSelection> &selection)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    std::vector<std::size_t> boxes;
    std::vector<Real3> markers;
    std::vector<std::size_t> geometries;
    for (const TreeSelection &item : selection)
    {
        if (item.node == TreeNode::geometry)
        {
            geometries.push_back(item.index);
        }
        else if (item.node == TreeNode::box)
        {
            boxes.push_back(item.index);
        }
        else if (item.node == TreeNode::source &&
                 item.index < configuration.get_volumetric_sources().size())
        {
            const auto box = configuration.find_box_region(
                configuration.get_volumetric_sources().at(item.index).get_box_region());
            if (box.has_value())
            {
                boxes.push_back(*box);
            }
            markers.push_back(configuration.get_seed_point(item.index));
        }
    }
    post_processor->set_highlighted_boxes(boxes);
    post_processor->set_markers(markers);
    post_processor->set_highlighted_geometries(geometries);
    view->renderWindow()->Render();
}

void MainWindow::update_title()
{
    setWindowTitle(to_qstring(document.display_name()) +
                   QStringLiteral("[*] - ParticlesPlayground2"));
    setWindowModified(document.is_modified());
}

void MainWindow::update_actions()
{
    const std::vector<TreeSelection> items = selected_items();
    const auto deletable = [](const TreeSelection &item)
    {
        return item.node == TreeNode::box || item.node == TreeNode::source ||
               item.node == TreeNode::fluid_material || item.node == TreeNode::solid_material ||
               item.node == TreeNode::particle_group || item.node == TreeNode::geometry;
    };
    const bool all_deletable = !items.empty() && std::all_of(items.begin(), items.end(), deletable);
    duplicate_box_action->setEnabled(items.size() == 1 && items.front().node == TreeNode::box);
    delete_box_action->setEnabled(all_deletable);
    if (items.size() > 1)
    {
        delete_box_action->setText(tr("&Delete %1 selected items").arg(items.size()));
    }
    else
    {
        const TreeNode node = items.empty() ? TreeNode::none : items.front().node;
        QString text = tr("&Delete box region");
        if (node == TreeNode::source)
        {
            text = tr("&Delete volumetric source");
        }
        else if (node == TreeNode::fluid_material || node == TreeNode::solid_material)
        {
            text = tr("&Delete material");
        }
        else if (node == TreeNode::particle_group)
        {
            text = tr("&Delete particle group");
        }
        else if (node == TreeNode::geometry)
        {
            text = tr("&Delete geometry");
        }
        delete_box_action->setText(text);
    }
}

std::vector<TreeSelection> MainWindow::selected_items() const
{
    std::vector<TreeSelection> items;
    for (const QTreeWidgetItem *item : tree->selectedItems())
    {
        items.push_back({
            static_cast<TreeNode>(item->data(0, node_role).toInt()),
            static_cast<std::size_t>(item->data(0, index_role).toULongLong()),
        });
    }
    // In tree order: by kind of item, then by position
    std::sort(items.begin(), items.end(), [](const TreeSelection &a, const TreeSelection &b)
              { return a.node != b.node ? a.node < b.node : a.index < b.index; });
    return items;
}

TreeSelection MainWindow::lead_selection() const
{
    const QTreeWidgetItem *current = tree->currentItem();
    if (current != nullptr && current->isSelected())
    {
        return current_selection();
    }
    const std::vector<TreeSelection> items = selected_items();
    return items.empty() ? TreeSelection{} : items.front();
}

std::vector<std::size_t> MainWindow::selected_indices(TreeNode node) const
{
    std::vector<std::size_t> indices;
    for (const TreeSelection &item : selected_items())
    {
        if (item.node == node)
        {
            indices.push_back(item.index);
        }
    }
    return indices;
}

TreeSelection MainWindow::current_selection() const
{
    const QTreeWidgetItem *item = tree->currentItem();
    if (item == nullptr)
    {
        return {};
    }
    return {
        static_cast<TreeNode>(item->data(0, node_role).toInt()),
        static_cast<std::size_t>(item->data(0, index_role).toULongLong()),
    };
}

QTreeWidgetItem *MainWindow::tree_item(TreeSelection selection) const
{
    switch (selection.node)
    {
    case TreeNode::project:
        return project_item;
    case TreeNode::regions:
        return regions_item;
    case TreeNode::domain:
        return domain_item;
    case TreeNode::global_settings:
        return global_settings_item;
    case TreeNode::solver:
        return solver_item;
    case TreeNode::particles:
        return particles_item;
    case TreeNode::box:
        return regions_item->child(static_cast<int>(selection.index));
    case TreeNode::sources:
        return sources_item;
    case TreeNode::source:
        return sources_item->child(static_cast<int>(selection.index));
    case TreeNode::geometries:
        return geometries_item;
    case TreeNode::geometry:
        return geometries_item->child(static_cast<int>(selection.index));
    case TreeNode::particle_groups:
        return groups_item;
    case TreeNode::particle_group:
        return groups_item->child(static_cast<int>(selection.index));
    case TreeNode::materials:
        return materials_item;
    case TreeNode::fluid_material:
        return materials_item->child(static_cast<int>(selection.index));
    case TreeNode::solid_material:
        // after the fluid materials
        return materials_item->child(static_cast<int>(
            document.get_configuration().get_materials(MaterialType::fluid).size() +
            selection.index));
    case TreeNode::none:
        break;
    }
    return nullptr;
}

// --- reacting to the user -------------------------------------------------------------

void MainWindow::try_edit(const std::function<TreeSelection()> &edit, bool keep_selection)
{
    const TreeSelection previous_selection = lead_selection();
    const std::vector<TreeSelection> previous_items = selected_items();
    try
    {
        const TreeSelection selection = edit();
        refresh(CameraUpdate::keep, selection,
                keep_selection ? previous_items : std::vector<TreeSelection>{});
        show_status(QString());
    }
    catch (const std::exception &error)
    {
        // put the widgets (and the selection) back to what the document holds
        refresh(CameraUpdate::keep, previous_selection, previous_items);
        show_error(to_qstring(error.what()));
    }
}

void MainWindow::on_tree_selection_changed()
{
    if (refreshing)
    {
        return;
    }
    refresh_settings_editor();
    show_selection_in_3d(selected_items());
    update_actions();
}

void MainWindow::on_tree_context_menu(const QPoint &position)
{
    QTreeWidgetItem *item = tree->itemAt(position);
    if (item == nullptr)
    {
        return;
    }
    if (!item->isSelected())
    {
        tree->setCurrentItem(item); // a right-click on a selected item keeps the selection
    }
    QMenu menu(this);
    fill_tree_menu(menu, static_cast<TreeNode>(item->data(0, node_role).toInt()));
    if (!menu.isEmpty())
    {
        menu.exec(tree->viewport()->mapToGlobal(position));
    }
}

void MainWindow::fill_tree_menu(QMenu &menu, TreeNode node) const
{
    if (node == TreeNode::regions || node == TreeNode::box)
    {
        menu.addAction(add_box_action);
    }
    if (node == TreeNode::box)
    {
        menu.addAction(duplicate_box_action);
        menu.addAction(delete_box_action);
    }
    if (node == TreeNode::geometries || node == TreeNode::geometry)
    {
        menu.addAction(add_geometry_action);
    }
    if (node == TreeNode::geometry)
    {
        menu.addAction(delete_box_action);
    }
    if (node == TreeNode::materials || node == TreeNode::fluid_material ||
        node == TreeNode::solid_material)
    {
        menu.addAction(add_fluid_material_action);
        menu.addAction(add_solid_material_action);
    }
    if (node == TreeNode::fluid_material || node == TreeNode::solid_material)
    {
        menu.addAction(delete_box_action);
    }
    if (node == TreeNode::particle_groups || node == TreeNode::particle_group)
    {
        menu.addAction(add_group_action);
    }
    if (node == TreeNode::particle_group)
    {
        menu.addAction(delete_box_action);
    }
    if (node == TreeNode::sources || node == TreeNode::source)
    {
        menu.addAction(add_source_action);
    }
    if (node == TreeNode::source)
    {
        menu.addAction(delete_box_action);
    }
}

bool MainWindow::save_manual_screenshots(const QString &folder)
{
    const QDir directory(folder);
    const auto save =
        [this, &directory](const TreeSelection &selection, const QString &name, bool with_menu)
    {
        tree->setCurrentItem(tree_item(selection));
        QApplication::processEvents();
        view->renderWindow()->Render();
        QPixmap picture = grab(); // the window draws itself, nothing else can be in the picture
        if (with_menu)
        {
            // The right-click menu, drawn where it opens: on the item, a little to the right
            QMenu menu;
            fill_tree_menu(menu, selection.node);
            menu.adjustSize();
            const QRect item_rectangle = tree->visualItemRect(tree_item(selection));
            const QPoint corner = tree->viewport()->mapTo(
                this, item_rectangle.topLeft() +
                          QPoint(item_rectangle.height(), item_rectangle.height() / 2));
            QPainter painter(&picture);
            painter.drawPixmap(corner, menu.grab());
        }
        return save_png(picture.toImage(), directory.filePath(name));
    };

    const auto &configuration = document.get_configuration();
    // A box region that is not the domain, so the picture shows both (the domain is box 0 in
    // the dam break example)
    std::size_t box_index = 0;
    for (std::size_t i = 0; i < configuration.get_box_regions().size(); ++i)
    {
        if (configuration.get_box_regions().at(i).get_name() != configuration.get_domain_name())
        {
            box_index = i;
            break;
        }
    }

    bool saved = save({TreeNode::project}, QStringLiteral("ui_project.png"), false);
    if (!configuration.get_box_regions().empty())
    {
        saved =
            save({TreeNode::box, box_index}, QStringLiteral("ui_box_region.png"), false) && saved;
    }
    saved = save({TreeNode::domain}, QStringLiteral("ui_domain.png"), false) && saved;
    saved =
        save({TreeNode::global_settings}, QStringLiteral("ui_global_settings.png"), false) && saved;
    saved = save({TreeNode::solver}, QStringLiteral("ui_solver.png"), false) && saved;
    saved = save({TreeNode::regions}, QStringLiteral("ui_add_box_region.png"), true) && saved;
    update_actions(); // the menu shows the texts of the selected item
    saved =
        save({TreeNode::sources}, QStringLiteral("ui_add_volumetric_source.png"), true) && saved;
    saved = save({TreeNode::materials}, QStringLiteral("ui_add_material.png"), true) && saved;
    saved = save({TreeNode::particle_groups}, QStringLiteral("ui_add_particle_group.png"), true) &&
            saved;
    if (!configuration.get_particle_groups().empty())
    {
        saved =
            save({TreeNode::particle_group, 0}, QStringLiteral("ui_particle_group.png"), false) &&
            saved;
    }
    if (!configuration.get_materials(MaterialType::fluid).empty())
    {
        saved =
            save({TreeNode::fluid_material, 0}, QStringLiteral("ui_fluid_material.png"), false) &&
            saved;
    }
    if (!configuration.get_volumetric_sources().empty())
    {
        saved =
            save({TreeNode::source, 0}, QStringLiteral("ui_volumetric_source.png"), false) && saved;
    }
    // Two box regions selected together (Ctrl+click): edited at once, both drawn in red
    if (configuration.get_box_regions().size() >= 3)
    {
        tree->setCurrentItem(regions_item->child(1));
        regions_item->child(2)->setSelected(true);
        QApplication::processEvents();
        view->renderWindow()->Render();
        saved = save_png(grab().toImage(),
                         directory.filePath(QStringLiteral("ui_multiple_selection.png"))) &&
                saved;
    }
    // Last, as the particles then stay in the view: Initialize Simulation, as if the button
    // was pressed (it writes the particles file next to the configuration file, a copy in tmp\)
    if (document.has_file())
    {
        initialize_simulation();
        if (!configuration.get_geometries().empty())
        {
            saved =
                save({TreeNode::geometry, 0}, QStringLiteral("ui_geometry.png"), false) && saved;
        }
        saved = save({TreeNode::particles}, QStringLiteral("ui_particles.png"), false) && saved;
        // Colored by the height (an edit of the copy in tmp\, which is never saved)
        try_edit(
            [this]
            {
                document.set_particles_coloring(
                    ParticleColoring{Quantity::particle_positions, ColorComponent::y});
                return TreeSelection{TreeNode::particles};
            });
        saved =
            save({TreeNode::particles}, QStringLiteral("ui_particles_colored.png"), false) && saved;
        // A short run (0.1 s, an output every 0.01 s: 10 outputs in tmp\), colored by the speed
        try_edit(
            [this]
            {
                document.set_simulation_time(0.1);
                document.set_particles_coloring(ParticleColoring{
                    Quantity::particle_velocities,
                    ColorComponent::magnitude,
                });
                return TreeSelection{TreeNode::solver};
            });
        start_simulation();
        saved = save({TreeNode::solver}, QStringLiteral("ui_simulation.png"), false) && saved;
        // The Record button without its dialog: a video of those outputs, in the tmp folder
        saved = record_video(QString::fromStdString(
                    (project_folder() / "manual_screenshots.mp4").string())) &&
                saved;
    }
    return saved;
}

void MainWindow::on_project_name_edited()
{
    if (refreshing)
    {
        return;
    }
    const std::string name = project_name_edit->text().toStdString();
    try_edit(
        [this, &name]
        {
            document.set_project_name(name);
            return current_selection();
        });
}

void MainWindow::on_domain_chosen(int combo_index)
{
    if (refreshing)
    {
        return;
    }
    const auto &boxes = document.get_configuration().get_box_regions();
    const std::string name = combo_index <= 0
                                 ? std::string()
                                 : boxes.at(static_cast<std::size_t>(combo_index - 1)).get_name();
    try_edit(
        [this, &name]
        {
            document.set_domain_name(name);
            return current_selection();
        });
}

void MainWindow::on_ruler_divisions_edited(int divisions)
{
    if (refreshing)
    {
        return;
    }
    try_edit(
        [this, divisions]
        {
            document.set_domain_ruler_divisions(divisions);
            return current_selection();
        });
}

void MainWindow::on_gravity_component_edited(int axis)
{
    if (refreshing)
    {
        return;
    }
    Real3 gravity = document.get_configuration().get_gravity();
    const auto value =
        static_cast<Real>(gravity_fields.at(static_cast<std::size_t>(axis))->value());
    switch (axis)
    {
    case 0:
        gravity.x = value;
        break;
    case 1:
        gravity.y = value;
        break;
    default:
        gravity.z = value;
        break;
    }
    try_edit(
        [this, &gravity]
        {
            document.set_gravity(gravity);
            return current_selection();
        });
}

void MainWindow::on_maximum_expected_velocity_edited()
{
    if (refreshing || !maximum_expected_velocity_edit->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(maximum_expected_velocity_edit->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    try_edit(
        [this, value]
        {
            document.set_maximum_expected_velocity(static_cast<Real>(value));
            return current_selection();
        });
}

void MainWindow::on_particles_color_chosen(int combo_index)
{
    const std::vector<ParticleColoring> options = coloring_options();
    if (refreshing || combo_index < 0 || static_cast<std::size_t>(combo_index) >= options.size())
    {
        return;
    }
    const ParticleColoring coloring = options.at(static_cast<std::size_t>(combo_index));
    try_edit(
        [this, &coloring]
        {
            document.set_particles_coloring(coloring);
            return current_selection();
        });
}

void MainWindow::on_particles_opacity_edited(double opacity)
{
    if (refreshing)
    {
        return;
    }
    try_edit(
        [this, opacity]
        {
            document.set_particles_opacity(static_cast<Real>(opacity));
            return current_selection();
        });
}

void MainWindow::on_start_simulation()
{
    start_simulation();
}

bool MainWindow::start_simulation()
{
    if (!document.has_file())
    {
        show_error(tr("Start Simulation: save the configuration file first, then press "
                      "Initialize Simulation."));
        return false;
    }
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const std::filesystem::path project_folder = this->project_folder();
    const std::string run_mode = configuration.get_run_mode() == RunMode::gpu ? "GPU" : "CPU";

    // The window only repaints while the simulation runs: no click or key can start another
    stop_playing();
    initialize_button->setEnabled(false);
    start_simulation_button->setEnabled(false);
    update_playback_controls();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QElapsedTimer clock;
    clock.start();
    const auto finish = [this]
    {
        QApplication::restoreOverrideCursor();
        initialize_button->setEnabled(true);
        start_simulation_button->setEnabled(true);
        update_playback_controls();
    };
    session_log.event("Start Simulation (" + run_mode + "): until " +
                      std::to_string(configuration.get_simulation_time()) + " s, an output every " +
                      std::to_string(configuration.get_output_interval()) + " s");
    try
    {
        ParticlesPlaygroundSolver solver;
        solver.set_configuration(configuration);
        solver.set_project_folder(project_folder);
        const SimulationSummary summary = solver.start_simulation(
            [this](const SimulationProgress &progress)
            {
                statusBar()->setStyleSheet(QString());
                statusBar()->showMessage(tr("Simulating: t = %1 s of %2 s, output %3 written")
                                             .arg(progress.time)
                                             .arg(progress.simulation_time)
                                             .arg(progress.output_index));
                QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
                return true;
            });

        // The last output, read back from disk, is what the view shows
        PlaygroundIOManager reader;
        reader.set_project_folder(project_folder, IOMode::read);
        const std::vector<Real> times = reader.read_timeset();
        const int last_output = static_cast<int>(times.size()) - 1;
        QuantitiesManager read_back;
        reader.read_output(last_output, read_back);
        post_processor->set_particles(read_back);
        view->renderWindow()->Render();
        finish();
        refresh_outputs(last_output); // the list of outputs, on the one shown

        const double seconds = static_cast<double>(clock.elapsed()) / 1000.0;
        session_log.event(
            "Simulation finished (" + run_mode + ") at t = " + std::to_string(summary.final_time) +
            " s: " + std::to_string(summary.number_of_steps) + " steps, " +
            std::to_string(summary.outputs_written) + " outputs written to " +
            reader.get_outputs_folder().string() + ", timeset of " + std::to_string(times.size()) +
            " outputs, in " + std::to_string(seconds) + " s; showing output " +
            std::to_string(last_output) + " (t = " + std::to_string(times.back()) + " s)");
        show_status(tr("Simulation finished: t = %1 s, %2 steps, %3 outputs, %4 s (%5). Showing "
                       "output %6.")
                        .arg(summary.final_time)
                        .arg(summary.number_of_steps)
                        .arg(summary.outputs_written)
                        .arg(seconds, 0, 'f', 1)
                        .arg(QString::fromStdString(run_mode))
                        .arg(last_output));
        return true;
    }
    catch (const std::exception &error)
    {
        finish();
        show_error(tr("Start Simulation: %1").arg(to_qstring(error.what())));
        return false;
    }
}

void MainWindow::on_initialize_simulation()
{
    initialize_simulation();
}

bool MainWindow::initialize_simulation()
{
    if (!document.has_file())
    {
        show_error(tr("Initialize Simulation: save the configuration file first. The outputs "
                      "are written next to it."));
        return false;
    }
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const std::filesystem::path project_folder = this->project_folder();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    try
    {
        // 1. the solver makes the particles from the configuration as it is in the window, puts
        // them in its quantities manager and writes them as the output of time zero
        ParticlesPlaygroundSolver solver;
        solver.set_configuration(configuration);
        solver.set_geometry_folder(document.get_folder());
        solver.set_project_folder(project_folder);
        solver.initialize();
        const std::size_t created = solver.get_number_of_particles();
        const PlaygroundIOManager &written = solver.get_io_manager();

        // 2. read back from the files: the view shows what they hold
        PlaygroundIOManager reader;
        reader.set_project_folder(project_folder, IOMode::read);
        const std::vector<Real> times = reader.read_timeset();
        QuantitiesManager read_back;
        reader.read_output(0, read_back);
        const std::size_t read = read_back.get_scope_size(QuantityScope::particle_data);
        post_processor->set_particles(read_back);
        view->renderWindow()->Render();
        QApplication::restoreOverrideCursor();

        session_log.event(
            "Initialize Simulation: " + std::to_string(created) + " particles created from " +
            std::to_string(configuration.get_volumetric_sources().size()) +
            " volumetric sources; written to " + written.get_output_path(0).string() + " and " +
            written.get_timeset_path().string() + "; read back: " + std::to_string(read) +
            " particles, timeset of " + std::to_string(times.size()) + " output(s)" +
            (times.empty() ? std::string()
                           : ", output 0 at t = " + std::to_string(times[0]) + " s") +
            "; " + std::to_string(read_back.get_scope_size(QuantityScope::triangle_data)) +
            " triangles and " +
            std::to_string(read_back.get_scope_size(QuantityScope::vertex_data)) + " vertices");
        if (read != created || times.size() != 1 || times[0] != 0.0)
        {
            show_error(tr("Initialize Simulation: the files read back differ from what was "
                          "written (%1 particles written, %2 read). The Session Log has the "
                          "details.")
                           .arg(created)
                           .arg(read));
            return false;
        }
        refresh_outputs(0); // the list of outputs, on the one shown
        show_status(tr("Initialized: %1 particles, written to %2 (time 0) and read back.")
                        .arg(created)
                        .arg(QString::fromStdString(written.get_output_path(0).string())));
        return true;
    }
    catch (const std::exception &error)
    {
        QApplication::restoreOverrideCursor();
        show_error(tr("Initialize Simulation: %1").arg(to_qstring(error.what())));
        return false;
    }
}

void MainWindow::on_simulation_time_edited()
{
    if (refreshing || !simulation_time_edit->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(simulation_time_edit->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    try_edit(
        [this, value]
        {
            document.set_simulation_time(static_cast<Real>(value));
            return current_selection();
        });
}

void MainWindow::on_run_mode_chosen(int combo_index)
{
    if (refreshing || combo_index < 0 ||
        static_cast<std::size_t>(combo_index) >= all_run_modes.size())
    {
        return;
    }
    const RunMode mode = all_run_modes.at(static_cast<std::size_t>(combo_index));
    try_edit(
        [this, mode]
        {
            document.set_run_mode(mode);
            return current_selection();
        });
}

void MainWindow::on_output_interval_edited()
{
    if (refreshing || !output_interval_edit->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(output_interval_edit->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    try_edit(
        [this, value]
        {
            document.set_output_interval(static_cast<Real>(value));
            return current_selection();
        });
}

void MainWindow::on_kernel_type_chosen(int combo_index)
{
    if (refreshing || combo_index < 0 ||
        static_cast<std::size_t>(combo_index) >= all_kernel_types.size())
    {
        return;
    }
    const KernelType type = all_kernel_types.at(static_cast<std::size_t>(combo_index));
    try_edit(
        [this, type]
        {
            document.set_kernel_type(type);
            return current_selection();
        });
}

void MainWindow::on_add_box()
{
    try_edit([this] { return TreeSelection{TreeNode::box, document.add_box()}; });
    regions_item->setExpanded(true); // show the new box region
}

void MainWindow::on_duplicate_box()
{
    const TreeSelection selection = current_selection();
    if (selection.node == TreeNode::box)
    {
        try_edit([this, &selection]
                 { return TreeSelection{TreeNode::box, document.duplicate_box(selection.index)}; });
    }
}

void MainWindow::on_delete_selected()
{
    const std::vector<std::size_t> boxes = selected_indices(TreeNode::box);
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    const std::vector<std::size_t> fluids = selected_indices(TreeNode::fluid_material);
    const std::vector<std::size_t> solids = selected_indices(TreeNode::solid_material);
    const std::vector<std::size_t> groups = selected_indices(TreeNode::particle_group);
    const std::vector<std::size_t> geometries = selected_indices(TreeNode::geometry);
    if (boxes.empty() && sources.empty() && fluids.empty() && solids.empty() && groups.empty() &&
        geometries.empty())
    {
        return;
    }
    // Afterwards select the item that takes the place of the first deleted one
    TreeSelection next{TreeNode::materials};
    if (!boxes.empty())
    {
        next = {TreeNode::box, boxes.front()};
    }
    else if (!geometries.empty())
    {
        next = {TreeNode::geometry, geometries.front()};
    }
    else if (!sources.empty())
    {
        next = {TreeNode::source, sources.front()};
    }
    else if (!groups.empty())
    {
        next = {TreeNode::particle_group, groups.front()};
    }
    else if (!fluids.empty())
    {
        next = {TreeNode::fluid_material, fluids.front()};
    }
    else
    {
        next = {TreeNode::solid_material, solids.front()};
    }
    try_edit(
        [this, &boxes, &sources, &fluids, &solids, &groups, &geometries, &next]
        {
            document.remove_items(boxes, sources, fluids, solids, groups, geometries);
            if (!geometries.empty())
            {
                store_geometries();
            }
            return next;
        });
}

void MainWindow::on_add_material(MaterialType type)
{
    const TreeNode node =
        type == MaterialType::fluid ? TreeNode::fluid_material : TreeNode::solid_material;
    try_edit([this, type, node] { return TreeSelection{node, document.add_material(type)}; });
    materials_item->setExpanded(true); // show the new material
}

void MainWindow::on_add_particle_group()
{
    try_edit([this]
             { return TreeSelection{TreeNode::particle_group, document.add_particle_group()}; });
    groups_item->setExpanded(true); // show the new group
}

void MainWindow::store_geometries()
{
    if (!document.has_file())
    {
        return; // no project folder yet: stored when the configuration is saved
    }
    try
    {
        for (const std::string &error :
             store_project_geometries(document.get_configuration().get_geometries(),
                                      document.get_folder(), project_folder()))
        {
            session_log.event("Not stored in the project folder: " + error);
        }
    }
    catch (const std::exception &error)
    {
        session_log.event(std::string("Could not store the geometries: ") + error.what());
        show_error(tr("Could not store the geometries: %1").arg(to_qstring(error.what())));
    }
}

void MainWindow::on_geometry_edge_size_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::geometry ||
        !geometry_edge_size_edit->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(geometry_edge_size_edit->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    const std::vector<std::size_t> geometries = selected_indices(TreeNode::geometry);
    try_edit(
        [this, &selection, &geometries, value]
        {
            document.set_geometries_maximum_edge_size(geometries, static_cast<Real>(value));
            store_geometries();
            return selection;
        },
        true);
}

void MainWindow::on_add_geometry()
{
    const QStringList files =
        QFileDialog::getOpenFileNames(this, tr("Add STL files"), to_qstring(document.get_folder()),
                                      tr("STL files (*.stl);;All files (*)"));
    for (const QString &file : files)
    {
        try_edit(
            [this, &file]
            {
                return TreeSelection{
                    TreeNode::geometry,
                    document.add_geometry(to_path(QFileInfo(file).absoluteFilePath())),
                };
            });
    }
    if (!files.isEmpty())
    {
        store_geometries();
        geometries_item->setExpanded(true); // show the new geometries
        post_processor->reset_camera();     // a new geometry may be anywhere
        view->renderWindow()->Render();
    }
}

void MainWindow::on_geometry_name_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::geometry || !geometry_name_edit->isModified())
    {
        return;
    }
    GeometryDefinition geometry = document.get_configuration().get_geometries().at(selection.index);
    geometry.set_name(geometry_name_edit->text().toStdString());
    try_edit(
        [this, &selection, &geometry]
        {
            document.replace_geometry(selection.index, geometry);
            store_geometries();
            return selection;
        });
}

void MainWindow::on_geometry_file_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::geometry || !geometry_file_edit->isModified())
    {
        return;
    }
    // the file as typed, relative to the folder of the configuration file
    GeometryDefinition typed;
    typed.set_file(geometry_file_edit->text().toStdString());
    if (typed.get_file().empty())
    {
        refresh_settings_editor(); // a geometry always has a file
        return;
    }
    const std::filesystem::path file = geometry_file_path(typed, document.get_folder());
    try_edit(
        [this, &selection, &file]
        {
            document.set_geometry_file(selection.index, file);
            store_geometries();
            return selection;
        });
}

void MainWindow::on_geometry_browse()
{
    const TreeSelection selection = lead_selection();
    if (selection.node != TreeNode::geometry)
    {
        return;
    }
    const GeometryDefinition &geometry =
        document.get_configuration().get_geometries().at(selection.index);
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Choose an STL file"),
        to_qstring(geometry_file_path(geometry, document.get_folder())),
        tr("STL files (*.stl);;All files (*)"));
    if (file.isEmpty())
    {
        return;
    }
    try_edit(
        [this, &selection, &file]
        {
            document.set_geometry_file(selection.index,
                                       to_path(QFileInfo(file).absoluteFilePath()));
            store_geometries();
            return selection;
        });
}

void MainWindow::on_group_name_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::particle_group || !group_name_edit->isModified())
    {
        return;
    }
    ParticleGroupDefinition group =
        document.get_configuration().get_particle_groups().at(selection.index);
    group.set_name(group_name_edit->text().toStdString());
    try_edit(
        [this, &selection, &group]
        {
            document.replace_particle_group(selection.index, group);
            return selection;
        });
}

void MainWindow::on_group_property_edited(ParticleGroupProperty property, QLineEdit *field)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::particle_group || !field->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(field->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    const std::vector<std::size_t> groups = selected_indices(TreeNode::particle_group);
    try_edit(
        [this, &selection, &groups, property, value]
        {
            document.set_particle_groups_property(groups, property, static_cast<Real>(value));
            return selection;
        },
        true);
}

void MainWindow::on_group_material_chosen(int combo_index)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::particle_group || combo_index < 0)
    {
        return;
    }
    const std::string material =
        group_material_combo->itemData(combo_index).toString().toStdString();
    const std::vector<std::size_t> groups = selected_indices(TreeNode::particle_group);
    try_edit(
        [this, &selection, &groups, &material]
        {
            document.set_particle_groups_material(groups, material);
            return selection;
        },
        true);
}

std::optional<MaterialType> MainWindow::selected_material_type() const
{
    const TreeSelection selection = lead_selection();
    if (selection.node == TreeNode::fluid_material)
    {
        return MaterialType::fluid;
    }
    if (selection.node == TreeNode::solid_material)
    {
        return MaterialType::solid;
    }
    return std::nullopt;
}

void MainWindow::on_material_name_edited()
{
    const TreeSelection selection = lead_selection();
    const auto type = selected_material_type();
    if (refreshing || !type.has_value() || !material_name_edit->isModified())
    {
        return;
    }
    MaterialDefinition material =
        document.get_configuration().get_materials(*type).at(selection.index);
    material.set_name(material_name_edit->text().toStdString());
    try_edit(
        [this, &selection, &material, type]
        {
            document.replace_material(*type, selection.index, material);
            return selection;
        });
}

void MainWindow::on_material_property_edited(MaterialProperty property, QLineEdit *field)
{
    const TreeSelection selection = lead_selection();
    const auto type = selected_material_type();
    if (refreshing || !type.has_value() || !field->isModified())
    {
        return;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(field->text(), &ok);
    if (!ok)
    {
        return; // empty, or not a number yet: nothing to apply
    }
    const std::vector<std::size_t> materials = selected_indices(selection.node);
    try_edit(
        [this, &selection, &materials, type, property, value]
        {
            document.set_materials_property(*type, materials, property, static_cast<Real>(value));
            return selection;
        },
        true);
}

void MainWindow::on_add_source()
{
    try_edit([this] { return TreeSelection{TreeNode::source, document.add_volumetric_source()}; });
    sources_item->setExpanded(true); // show the new source
}

void MainWindow::on_source_name_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source || !source_name_edit->isModified())
    {
        return;
    }
    VolumetricSource source =
        document.get_configuration().get_volumetric_sources().at(selection.index);
    source.set_name(source_name_edit->text().toStdString());
    try_edit(
        [this, &selection, &source]
        {
            document.replace_volumetric_source(selection.index, source);
            return selection;
        });
}

void MainWindow::on_source_box_chosen(int combo_index)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source || combo_index < 0)
    {
        return;
    }
    const std::string box = source_box_combo->itemText(combo_index).toStdString();
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    try_edit(
        [this, &selection, &sources, &box]
        {
            document.set_sources_box_region(sources, box);
            return selection;
        },
        true);
}

void MainWindow::on_source_group_chosen(int combo_index)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source || combo_index < 0)
    {
        return;
    }
    const std::string group = source_group_combo->itemText(combo_index).toStdString();
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    try_edit(
        [this, &selection, &sources, &group]
        {
            document.set_sources_particle_group(sources, group);
            return selection;
        },
        true);
}

void MainWindow::on_seed_mode_clicked(SeedPointMode mode)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source)
    {
        return;
    }
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    try_edit(
        [this, &selection, &sources, mode]
        {
            // To custom: each source starts from its center, which is inside its box
            document.set_sources_seed_point_mode(sources, mode);
            return selection;
        },
        true);
}

void MainWindow::on_seed_component_edited(int axis)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source)
    {
        return;
    }
    const MixedValueSpinBox *spin_box = seed_point.at(static_cast<std::size_t>(axis));
    if (spin_box->is_mixed())
    {
        return; // "(several)" is a mark, never a value
    }
    const auto value = static_cast<Real>(spin_box->value());
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    try_edit(
        [this, &selection, &sources, axis, value]
        {
            document.set_sources_seed_point_component(sources, axis, value);
            return selection;
        },
        true);
}

void MainWindow::on_seed_component_shifted(int axis, double delta)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::source)
    {
        return;
    }
    const std::vector<std::size_t> sources = selected_indices(TreeNode::source);
    try_edit(
        [this, &selection, &sources, axis, delta]
        {
            document.shift_sources_seed_point_component(sources, axis, static_cast<Real>(delta));
            return selection;
        },
        true);
}

void MainWindow::on_box_name_edited()
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::box || !box_name_edit->isModified())
    {
        return;
    }
    PlaygroundSmartBoxDefinition box =
        document.get_configuration().get_box_regions().at(selection.index);
    box.set_name(box_name_edit->text().toStdString());
    try_edit(
        [this, &selection, &box]
        {
            document.replace_box(selection.index, box);
            return selection;
        });
}

void MainWindow::on_box_component_edited(int which, int axis)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::box)
    {
        return;
    }
    const auto &row = which == 0 ? first_vector : second_vector;
    const MixedValueSpinBox *spin_box = row.at(static_cast<std::size_t>(axis));
    if (spin_box->is_mixed())
    {
        return; // "(several)" is a mark, never a value
    }
    const BoxVector vector = box_row_vector(which);
    const auto value = static_cast<Real>(spin_box->value());
    const std::vector<std::size_t> boxes = selected_indices(TreeNode::box);
    try_edit(
        [this, &selection, &boxes, vector, axis, value]
        {
            document.set_box_vector_component(boxes, vector, axis, value);
            return selection;
        },
        true);
}

void MainWindow::on_box_component_shifted(int which, int axis, double delta)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::box)
    {
        return;
    }
    const BoxVector vector = box_row_vector(which);
    const std::vector<std::size_t> boxes = selected_indices(TreeNode::box);
    try_edit(
        [this, &selection, &boxes, vector, axis, delta]
        {
            document.shift_box_vector_component(boxes, vector, axis, static_cast<Real>(delta));
            return selection;
        },
        true);
}

BoxVector MainWindow::box_row_vector(int which) const
{
    // The rows show the vectors of the way the lead box is defined
    const bool by_center = document.get_configuration()
                               .get_box_regions()
                               .at(lead_selection().index)
                               .get_definition_mode() == BoxDefinitionMode::center_and_dimensions;
    if (which == 0)
    {
        return by_center ? BoxVector::center : BoxVector::lower_limit;
    }
    return by_center ? BoxVector::dimensions : BoxVector::upper_limit;
}

void MainWindow::on_box_mode_clicked(BoxDefinitionMode mode)
{
    const TreeSelection selection = lead_selection();
    if (refreshing || selection.node != TreeNode::box)
    {
        return;
    }
    // The same boxes, described the other way: the numbers change, the boxes do not move
    const std::vector<std::size_t> boxes = selected_indices(TreeNode::box);
    try_edit(
        [this, &selection, &boxes, mode]
        {
            document.set_box_definition_mode(boxes, mode);
            return selection;
        },
        true);
}

void MainWindow::show_status(const QString &message)
{
    statusBar()->setStyleSheet(QString());
    statusBar()->showMessage(message, status_message_milliseconds);
}

void MainWindow::show_error(const QString &message)
{
    statusBar()->setStyleSheet(QStringLiteral("color: #b00020; font-weight: bold;"));
    statusBar()->showMessage(tr("Not applied: %1").arg(message), status_message_milliseconds);
    session_log.event("Not applied: " + message.toStdString());
}

QWidget *MainWindow::build_view_panel()
{
    // The playback bar: previous, play, stop, next, the list of outputs, record
    // Text symbols: the media icons of the Qt style are empty in some styles
    const auto tool_button = [](const QString &symbol, const QString &tip)
    {
        auto *button = new QToolButton();
        button->setText(symbol);
        button->setToolTip(tip);
        button->setMinimumWidth(28);
        return button;
    };
    previous_output_button = tool_button(QString(QChar(0x23EE)), tr("Previous output"));
    play_button = tool_button(QString(QChar(0x25B6)),
                              tr("Play: show the outputs one after the other, to the last one"));
    stop_button = tool_button(QString(QChar(0x23F9)), tr("Stop playing"));
    next_output_button = tool_button(QString(QChar(0x23ED)), tr("Next output"));
    // One step per output: dragging it shows the outputs as it passes them
    output_slider = new QSlider(Qt::Horizontal);
    output_slider->setRange(0, 0);
    output_slider->setPageStep(1);
    output_slider->setTickPosition(QSlider::TicksBelow);
    output_slider->setToolTip(tr("Drag to go through the outputs"));
    output_combo = new QComboBox();
    output_combo->setMinimumContentsLength(22);
    output_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    output_combo->setToolTip(tr("The outputs of outputs\\timeset.h5: choose one to load it from "
                                "disk and show it"));
    record_button = new QToolButton();
    record_button->setText(tr("Record"));
    record_button->setToolTip(tr("Records every output, from the first to the last, into a video "
                                 "file (MP4) you choose"));

    auto *bar = new QHBoxLayout();
    bar->setContentsMargins(4, 2, 4, 2);
    bar->addWidget(previous_output_button);
    bar->addWidget(play_button);
    bar->addWidget(stop_button);
    bar->addWidget(next_output_button);
    bar->addWidget(output_slider, 1); // the slider takes all the room the others leave
    bar->addWidget(new QLabel(tr("Output")));
    bar->addWidget(output_combo);
    bar->addWidget(record_button);

    auto *panel = new QWidget();
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addWidget(view, 1);

    playback_timer = new QTimer(this);
    playback_timer->setInterval(playback_frame_milliseconds);
    connect(playback_timer, &QTimer::timeout, this, &MainWindow::on_playback_tick);
    connect(previous_output_button, &QToolButton::clicked, this,
            [this] { show_output(output_combo->currentIndex() - 1); });
    connect(next_output_button, &QToolButton::clicked, this,
            [this] { show_output(output_combo->currentIndex() + 1); });
    connect(play_button, &QToolButton::clicked, this, &MainWindow::on_play);
    connect(stop_button, &QToolButton::clicked, this, &MainWindow::stop_playing);
    // activated: only a choice of the user, never a change made while filling the list
    connect(output_combo, &QComboBox::activated, this, [this](int index) { show_output(index); });
    connect(record_button, &QToolButton::clicked, this, &MainWindow::on_record);
    connect(output_slider, &QSlider::valueChanged, this, [this](int index) { show_output(index); });
    update_playback_controls();
    return panel;
}

std::filesystem::path MainWindow::project_folder() const
{
    return document.get_file_path().parent_path() /
           std::filesystem::u8path(document.get_configuration().get_project_name());
}

void MainWindow::refresh_outputs(std::optional<int> output_to_show)
{
    stop_playing();
    output_times.clear();
    if (document.has_file())
    {
        try
        {
            PlaygroundIOManager reader;
            reader.set_project_folder(project_folder(), IOMode::read);
            if (std::filesystem::exists(reader.get_timeset_path()))
            {
                output_times = reader.read_timeset();
            }
        }
        catch (const std::exception &error)
        {
            // no results yet (no outputs folder), or a timeset that cannot be read
            if (std::filesystem::exists(project_folder() /
                                        PlaygroundIOManager::outputs_folder_name))
            {
                session_log.event(std::string("Outputs: ") + error.what());
            }
        }
    }
    const QSignalBlocker blocker(output_combo);
    const QSignalBlocker slider_blocker(output_slider);
    output_slider->setRange(0, std::max(static_cast<int>(output_times.size()) - 1, 0));
    output_slider->setValue(0);
    output_combo->clear();
    for (std::size_t index = 0; index < output_times.size(); ++index)
    {
        output_combo->addItem(tr("%1  (t = %2 s)").arg(index).arg(output_times[index], 0, 'g', 6));
    }
    if (output_to_show.has_value() && *output_to_show >= 0 &&
        *output_to_show < output_combo->count())
    {
        output_combo->setCurrentIndex(*output_to_show);
        output_slider->setValue(*output_to_show);
    }
    update_playback_controls();
}

bool MainWindow::show_output(int index)
{
    if (index < 0 || index >= static_cast<int>(output_times.size()))
    {
        return false;
    }
    try
    {
        PlaygroundIOManager reader;
        reader.set_project_folder(project_folder(), IOMode::read);
        QuantitiesManager quantities;
        reader.read_output(index, quantities);
        post_processor->set_particles(quantities);
        view->renderWindow()->Render();
    }
    catch (const std::exception &error)
    {
        stop_playing();
        show_error(tr("Output %1: %2").arg(index).arg(to_qstring(error.what())));
        return false;
    }
    {
        const QSignalBlocker blocker(output_combo);
        const QSignalBlocker slider_blocker(output_slider);
        output_combo->setCurrentIndex(index);
        output_slider->setValue(index);
    }
    update_playback_controls();
    return true;
}

void MainWindow::update_playback_controls()
{
    const int count = output_combo->count();
    const int current = output_combo->currentIndex();
    const bool playing = playback_timer->isActive();
    const bool busy = recording || !initialize_button->isEnabled(); // recording or simulating
    previous_output_button->setEnabled(!busy && !playing && current > 0);
    next_output_button->setEnabled(!busy && !playing && current >= 0 && current < count - 1);
    play_button->setEnabled(!busy && !playing && count > 1);
    stop_button->setEnabled(playing);
    output_combo->setEnabled(!busy && !playing && count > 0);
    output_slider->setEnabled(!busy && !playing && count > 1);
    record_button->setEnabled(!busy && !playing && count > 0);
}

void MainWindow::on_play()
{
    if (output_combo->count() < 2)
    {
        return;
    }
    // From the start when the last output is shown
    if (output_combo->currentIndex() >= output_combo->count() - 1 && !show_output(0))
    {
        return;
    }
    playback_timer->start();
    update_playback_controls();
}

void MainWindow::on_playback_tick()
{
    const int next = output_combo->currentIndex() + 1;
    if (next >= output_combo->count() || !show_output(next) || next == output_combo->count() - 1)
    {
        stop_playing(); // the last output stays on the screen
    }
}

void MainWindow::stop_playing()
{
    if (playback_timer != nullptr && playback_timer->isActive())
    {
        playback_timer->stop();
    }
    if (output_combo != nullptr)
    {
        update_playback_controls();
    }
}

void MainWindow::on_record()
{
    if (output_times.empty())
    {
        return;
    }
    stop_playing();
    const QString default_path = QString::fromStdString(
        (project_folder() / (document.get_configuration().get_project_name() + ".mp4")).string());
    const QString path = QFileDialog::getSaveFileName(this, tr("Record a video of the outputs"),
                                                      default_path, tr("MP4 video (*.mp4)"));
    if (path.isEmpty())
    {
        return;
    }
    record_video(path);
}

bool MainWindow::record_video(const QString &path)
{
    const int first_shown = std::max(output_combo->currentIndex(), 0);
    recording = true;
    update_playback_controls();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto finish = [this]
    {
        QApplication::restoreOverrideCursor();
        recording = false;
        update_playback_controls();
    };
    try
    {
        post_processor->start_recording(to_path(path), video_frames_per_second);
        for (int index = 0; index < static_cast<int>(output_times.size()); ++index)
        {
            if (!show_output(index))
            {
                throw std::runtime_error("output " + std::to_string(index) + " cannot be read");
            }
            post_processor->record_frame();
            statusBar()->setStyleSheet(QString());
            statusBar()->showMessage(
                tr("Recording: output %1 of %2").arg(index).arg(output_times.size() - 1));
            QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        }
        const std::size_t frames = post_processor->finish_recording();
        finish();
        show_output(first_shown);
        session_log.event("Recorded " + std::to_string(frames) + " outputs into " +
                          path.toStdString() + " (" + std::to_string(video_frames_per_second) +
                          " frames per second)");
        show_status(tr("Video saved: %1 (%2 outputs, %3 frames per second).")
                        .arg(path)
                        .arg(frames)
                        .arg(video_frames_per_second));
        return true;
    }
    catch (const std::exception &error)
    {
        try
        {
            (void)post_processor->finish_recording();
        }
        catch (const std::exception &) // NOLINT(bugprone-empty-catch): the first error is shown
        {
        }
        finish();
        show_error(tr("Record: %1").arg(to_qstring(error.what())));
        return false;
    }
}

QWidget *MainWindow::build_session_log_panel()
{
    log_panel = new QGroupBox(tr("Session Log"), this);
    auto *layout = new QVBoxLayout(log_panel);
    log_view = new QPlainTextEdit(log_panel);
    layout->addWidget(log_view);
    log_view->setReadOnly(true);
    log_view->setLineWrapMode(QPlainTextEdit::NoWrap); // the columns stay aligned
    log_view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    // Each new entry is added at the end and scrolled into view
    session_log.set_listener(
        [this](const std::string &entry)
        {
            log_view->moveCursor(QTextCursor::End);
            log_view->insertPlainText(QString::fromStdString(entry));
            log_view->ensureCursorVisible();
        });
    return log_panel;
}

void MainWindow::start_session_log(bool write_file)
{
    if (write_file)
    {
        // One file per session in %LOCALAPPDATA%\ParticlesPlayground2\logs
        const QString folder =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
            QStringLiteral("/logs");
        if (QDir().mkpath(folder))
        {
            const QString file =
                QDir(folder).filePath(QString::fromStdString(session_log.session_file_name()));
            (void)session_log.set_file(to_path(QDir::toNativeSeparators(file)));
        }
    }
    session_log.session_started("ParticlesPlayground2");
}
