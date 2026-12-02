#include <gui/main_window.h>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStandardPaths>
#include <QTextCursor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QRadioButton>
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
#include <exception>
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
constexpr int spin_box_decimals = 6;
constexpr double spin_box_limit = 1.0e6;
constexpr double spin_box_step = 0.1;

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

QDoubleSpinBox *make_coordinate_spin_box(QWidget *parent)
{
    auto *spin_box = new QDoubleSpinBox(parent);
    spin_box->setRange(-spin_box_limit, spin_box_limit);
    spin_box->setDecimals(spin_box_decimals);
    spin_box->setSingleStep(spin_box_step);
    // Report the value when the user presses Enter, leaves the field or clicks an arrow, not on
    // every key stroke.
    spin_box->setKeyboardTracking(false);
    return spin_box;
}

Real3 read_vector(const std::array<QDoubleSpinBox *, 3> &spin_boxes)
{
    return {
        static_cast<Real>(spin_boxes.at(0)->value()),
        static_cast<Real>(spin_boxes.at(1)->value()),
        static_cast<Real>(spin_boxes.at(2)->value()),
    };
}

void show_vector(const std::array<QDoubleSpinBox *, 3> &spin_boxes, const Real3 &vector)
{
    spin_boxes.at(0)->setValue(vector.x);
    spin_boxes.at(1)->setValue(vector.y);
    spin_boxes.at(2)->setValue(vector.z);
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
    //   │ Project tree │ Settings Editor │   3D view    │   panels_splitter (left to right)
    //   ├──────────────┴─────────────────┴──────────────┤
    //   │ Session Log                                   │   main_splitter (top to bottom)
    //   └───────────────────────────────────────────────┘

    panels_splitter->addWidget(build_project_tree());
    panels_splitter->addWidget(build_settings_editor());
    panels_splitter->addWidget(view);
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
    tree->addAction(delete_box_action);

    // One top-level item per top-level key of the configuration file
    project_item = make_tree_item(nullptr, tr("Project"), TreeNode::project);
    regions_item = make_tree_item(nullptr, tr("Regions"), TreeNode::regions);
    domain_item = make_tree_item(nullptr, tr("Domain"), TreeNode::domain);
    sources_item = make_tree_item(nullptr, tr("Sources"), TreeNode::sources);
    tree->addTopLevelItems({project_item, regions_item, domain_item, sources_item});
    project_item->setToolTip(0, tr("project_name"));
    regions_item->setToolTip(0, tr("box_regions: right-click to add a box region"));
    domain_item->setToolTip(0, tr("domain"));
    sources_item->setToolTip(0, tr("sources: right-click to add a volumetric source"));

    connect(tree, &QTreeWidget::currentItemChanged, this, &MainWindow::on_tree_selection_changed);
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
    project_page = build_project_page();
    domain_page = build_domain_page();
    box_page = build_box_page();
    source_page = build_source_page();
    for (QWidget *page : {empty_page, project_page, domain_page, box_page, source_page})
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
        first_vector.at(column) = make_coordinate_spin_box(nullptr);
        second_vector.at(column) = make_coordinate_spin_box(nullptr);
        grid->addWidget(first_vector.at(column), 4, axis + 1);
        grid->addWidget(second_vector.at(column), 5, axis + 1);
        connect(first_vector.at(column), &QDoubleSpinBox::valueChanged, this,
                &MainWindow::on_box_values_edited);
        connect(second_vector.at(column), &QDoubleSpinBox::valueChanged, this,
                &MainWindow::on_box_values_edited);
    }

    connect(box_name_edit, &QLineEdit::editingFinished, this, &MainWindow::on_box_values_edited);
    connect(center_mode_button, &QRadioButton::toggled, this, &MainWindow::on_box_mode_changed);
    return make_page(this, grid, nullptr);
}

QWidget *MainWindow::build_source_page()
{
    auto *grid = new QGridLayout();

    grid->addWidget(new QLabel(tr("Name")), 0, 0);
    source_name_edit = new QLineEdit();
    source_name_edit->setToolTip(tr("name in the configuration file"));
    grid->addWidget(source_name_edit, 0, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Box region")), 1, 0);
    source_box_combo = new QComboBox();
    source_box_combo->setToolTip(tr("box_region in the configuration file"));
    grid->addWidget(source_box_combo, 1, 1, 1, 3);

    grid->addWidget(new QLabel(tr("Seed point")), 2, 0);
    seed_center_button = new QRadioButton(tr("Center of the box region"));
    seed_custom_button = new QRadioButton(tr("Custom point"));
    grid->addWidget(seed_center_button, 2, 1, 1, 3);
    grid->addWidget(seed_custom_button, 3, 1, 1, 3);

    grid->addWidget(new QLabel(tr("x")), 4, 1, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("y")), 4, 2, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("z")), 4, 3, Qt::AlignHCenter);
    grid->addWidget(new QLabel(tr("Point")), 5, 0);
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto column = static_cast<std::size_t>(axis);
        seed_point.at(column) = make_coordinate_spin_box(nullptr);
        seed_point.at(column)->setToolTip(tr("seed_point in the configuration file"));
        grid->addWidget(seed_point.at(column), 5, axis + 1);
        connect(seed_point.at(column), &QDoubleSpinBox::valueChanged, this,
                &MainWindow::on_source_values_edited);
    }
    auto *help = new QLabel(tr("The seed point must be inside the box region. With \"Center of "
                               "the box region\" it follows the box when the box moves."));
    help->setWordWrap(true);
    grid->addWidget(help, 6, 0, 1, 4);

    connect(source_name_edit, &QLineEdit::editingFinished, this,
            &MainWindow::on_source_values_edited);
    connect(source_box_combo, &QComboBox::currentIndexChanged, this,
            &MainWindow::on_source_values_edited);
    connect(seed_center_button, &QRadioButton::toggled, this, &MainWindow::on_source_values_edited);
    return make_page(this, grid, nullptr);
}

// --- files -------------------------------------------------------------------------

void MainWindow::new_file()
{
    if (!confirm_discard_changes())
    {
        return;
    }
    document.new_document();
    refresh(CameraUpdate::reset, {TreeNode::project});
    regions_item->setExpanded(true);
    sources_item->setExpanded(true);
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
    refresh(CameraUpdate::reset, {TreeNode::project});
    regions_item->setExpanded(true);
    sources_item->setExpanded(true);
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
    update_title();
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

void MainWindow::refresh(CameraUpdate camera, TreeSelection selection)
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
    qDeleteAll(sources_item->takeChildren());
    for (std::size_t index = 0; index < sources.size(); ++index)
    {
        make_tree_item(sources_item, to_qstring(sources.at(index).get_name()), TreeNode::source,
                       index);
    }
    tree->setCurrentItem(tree_item(selection));
    refreshing = false;

    refresh_settings_editor();

    post_processor->set_configuration(configuration, camera);
    show_selection_in_3d(current_selection());
    update_title();
    update_actions();
}

void MainWindow::refresh_settings_editor()
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const TreeSelection selection = current_selection();

    refreshing = true;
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
    case TreeNode::box:
        settings_title->setText(tr("Box region"));
        refresh_box_page(selection.index);
        settings_pages->setCurrentWidget(box_page);
        break;
    case TreeNode::source:
        settings_title->setText(tr("Volumetric source"));
        refresh_source_page(selection.index);
        settings_pages->setCurrentWidget(source_page);
        break;
    case TreeNode::regions:
    case TreeNode::sources:
    case TreeNode::none:
        // Regions and Sources have no settings of their own: their entries are their children
        settings_title->clear();
        settings_pages->setCurrentWidget(empty_page);
        break;
    }
    refreshing = false;
}

void MainWindow::refresh_box_page(std::size_t box_index)
{
    const PlaygroundSmartBoxDefinition &box =
        document.get_configuration().get_box_regions().at(box_index);
    box_name_edit->setText(to_qstring(box.get_name()));
    if (box.get_definition_mode() == BoxDefinitionMode::center_and_dimensions)
    {
        center_mode_button->setChecked(true);
        first_vector_label->setText(tr("Center"));
        second_vector_label->setText(tr("Dimensions"));
        show_vector(first_vector, box.get_box_center());
        show_vector(second_vector, box.get_box_dimensions());
    }
    else
    {
        limits_mode_button->setChecked(true);
        first_vector_label->setText(tr("Lower limit"));
        second_vector_label->setText(tr("Upper limit"));
        show_vector(first_vector, box.get_box_lower_bounds());
        show_vector(second_vector, box.get_box_upper_bounds());
    }
}

void MainWindow::refresh_source_page(std::size_t source_index)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    const VolumetricSource &source = configuration.get_volumetric_sources().at(source_index);
    source_name_edit->setText(to_qstring(source.get_name()));
    source_box_combo->clear();
    for (const PlaygroundSmartBoxDefinition &box : configuration.get_box_regions())
    {
        source_box_combo->addItem(to_qstring(box.get_name()));
    }
    source_box_combo->setCurrentText(to_qstring(source.get_box_region()));
    const bool custom = source.get_seed_point_mode() == SeedPointMode::custom;
    seed_custom_button->setChecked(custom);
    seed_center_button->setChecked(!custom);
    // The point in use: the center of the box (grayed, it follows the box) or the custom point
    show_vector(seed_point, configuration.get_seed_point(source_index));
    for (QDoubleSpinBox *spin_box : seed_point)
    {
        spin_box->setEnabled(custom);
    }
}

void MainWindow::show_selection_in_3d(const TreeSelection &selection)
{
    const ParticlesPlaygroundConfiguration &configuration = document.get_configuration();
    std::optional<std::size_t> box;
    std::optional<Real3> marker;
    if (selection.node == TreeNode::box)
    {
        box = selection.index;
    }
    else if (selection.node == TreeNode::source &&
             selection.index < configuration.get_volumetric_sources().size())
    {
        box = configuration.find_box_region(
            configuration.get_volumetric_sources().at(selection.index).get_box_region());
        marker = configuration.get_seed_point(selection.index);
    }
    post_processor->set_highlighted_box(box);
    post_processor->set_marker(marker);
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
    const TreeNode node = current_selection().node;
    duplicate_box_action->setEnabled(node == TreeNode::box);
    delete_box_action->setEnabled(node == TreeNode::box || node == TreeNode::source);
    delete_box_action->setText(node == TreeNode::source ? tr("&Delete volumetric source")
                                                        : tr("&Delete box region"));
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
    case TreeNode::box:
        return regions_item->child(static_cast<int>(selection.index));
    case TreeNode::sources:
        return sources_item;
    case TreeNode::source:
        return sources_item->child(static_cast<int>(selection.index));
    case TreeNode::none:
        break;
    }
    return nullptr;
}

// --- reacting to the user -------------------------------------------------------------

void MainWindow::try_edit(const std::function<TreeSelection()> &edit)
{
    const TreeSelection previous_selection = current_selection();
    try
    {
        const TreeSelection selection = edit();
        refresh(CameraUpdate::keep, selection);
        show_status(QString());
    }
    catch (const std::exception &error)
    {
        // put the widgets back to what the document holds
        refresh(CameraUpdate::keep, previous_selection);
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
    show_selection_in_3d(current_selection());
    update_actions();
}

void MainWindow::on_tree_context_menu(const QPoint &position)
{
    QTreeWidgetItem *item = tree->itemAt(position);
    if (item == nullptr)
    {
        return;
    }
    tree->setCurrentItem(item);
    QMenu menu(this);
    fill_tree_menu(menu, current_selection().node);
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
    saved = save({TreeNode::regions}, QStringLiteral("ui_add_box_region.png"), true) && saved;
    update_actions(); // the menu shows the texts of the selected item
    saved =
        save({TreeNode::sources}, QStringLiteral("ui_add_volumetric_source.png"), true) && saved;
    if (!configuration.get_volumetric_sources().empty())
    {
        saved =
            save({TreeNode::source, 0}, QStringLiteral("ui_volumetric_source.png"), false) && saved;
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
    const TreeSelection selection = current_selection();
    if (selection.node == TreeNode::box)
    {
        try_edit(
            [this, &selection]
            {
                document.remove_box(selection.index);
                return selection; // the next box takes its place (or the last one, or Regions)
            });
    }
    else if (selection.node == TreeNode::source)
    {
        try_edit(
            [this, &selection]
            {
                document.remove_volumetric_source(selection.index);
                return selection; // the next source takes its place (or the last, or Sources)
            });
    }
}

void MainWindow::on_add_source()
{
    try_edit([this] { return TreeSelection{TreeNode::source, document.add_volumetric_source()}; });
    sources_item->setExpanded(true); // show the new source
}

void MainWindow::on_source_values_edited()
{
    const TreeSelection selection = current_selection();
    if (refreshing || selection.node != TreeNode::source)
    {
        return;
    }
    VolumetricSource source;
    source.set_name(source_name_edit->text().toStdString());
    source.set_box_region(source_box_combo->currentText().toStdString());
    if (seed_custom_button->isChecked())
    {
        // Switching from the center: the custom point starts at the center, which is inside
        source.set_custom_seed_point(read_vector(seed_point));
    }
    else
    {
        source.set_seed_point_at_center();
    }
    try_edit(
        [this, &selection, &source]
        {
            document.replace_volumetric_source(selection.index, source);
            return selection;
        });
}

void MainWindow::on_box_values_edited()
{
    const TreeSelection selection = current_selection();
    if (refreshing || selection.node != TreeNode::box)
    {
        return;
    }
    PlaygroundSmartBoxDefinition box;
    box.set_name(box_name_edit->text().toStdString());
    const Real3 first = read_vector(first_vector);
    const Real3 second = read_vector(second_vector);
    try_edit(
        [this, &selection, &box, &first, &second]
        {
            if (center_mode_button->isChecked())
            {
                box.set_center_and_dimensions(first, second);
            }
            else
            {
                box.set_box_bounds(first, second);
            }
            document.replace_box(selection.index, box);
            return selection;
        });
}

void MainWindow::on_box_mode_changed()
{
    const TreeSelection selection = current_selection();
    if (refreshing || selection.node != TreeNode::box)
    {
        return;
    }
    // The same box, described the other way: the numbers in the fields change, the box does not.
    PlaygroundSmartBoxDefinition box =
        document.get_configuration().get_box_regions().at(selection.index);
    if (center_mode_button->isChecked())
    {
        box.set_center_and_dimensions(box.get_box_center(), box.get_box_dimensions());
    }
    else
    {
        box.set_box_bounds(box.get_box_lower_bounds(), box.get_box_upper_bounds());
    }
    try_edit(
        [this, &selection, &box]
        {
            document.replace_box(selection.index, box);
            return selection;
        });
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
