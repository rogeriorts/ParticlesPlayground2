// ppg_gui: the ParticlesPlayground2 window. Edit a configuration file and see it in 3D.
//
//   ppg_gui                              starts with a new, empty configuration
//   ppg_gui <configuration_file.json>    opens that file
//   ppg_gui --manual-screenshots <folder> <configuration_file.json>
//                                        saves the pictures of the user manual and quits

#include <QApplication>
#include <QLocale>
#include <QMessageBox>
#include <QStringList>
#include <QSurfaceFormat>
#include <QVTKOpenGLNativeWidget.h>
#include <cstdio>
#include <exception>
#include <gui/main_window.h>

namespace
{
// Size of the window in the pictures of the user manual
constexpr int manual_screenshot_width = 1500;
constexpr int manual_screenshot_height = 980;

int run(int argc, char **argv)
{
    // Must be set before the application is created. Transparent boxes are drawn with depth
    // peeling, which needs an alpha channel and no multisampling.
    QSurfaceFormat format = QVTKOpenGLNativeWidget::defaultFormat();
    format.setSamples(0);
    format.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);

    // Numbers are shown and typed with a dot (1.5), as in the configuration file, whatever the
    // regional settings of Windows say.
    QLocale::setDefault(QLocale::c());

    QApplication const application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ParticlesPlayground2"));
    try
    {
        MainWindow window;
        const QStringList arguments = QApplication::arguments();

        // For developers: ppg_gui --manual-screenshots <folder> <configuration.json>
        // saves the pictures of the user manual and quits (scripts\take_manual_screenshots.ps1)
        if (arguments.size() == 4 && arguments.at(1) == QStringLiteral("--manual-screenshots"))
        {
            window.setAttribute(Qt::WA_ShowWithoutActivating); // do not take the focus
            window.resize(manual_screenshot_width, manual_screenshot_height);
            window.start_session_log(false); // shown in the pictures, no log file
            window.show();
            if (!window.open_file(arguments.at(3)))
            {
                return 1;
            }
            QApplication::processEvents();
            return window.save_manual_screenshots(arguments.at(2)) ? 0 : 1;
        }

        window.restore_layout(); // the sizes of the last session
        window.start_session_log(true);
        if (arguments.size() > 1)
        {
            window.open_file(arguments.at(1));
        }
        window.show();
        return QApplication::exec();
    }
    catch (const std::exception &error)
    {
        // A windows application has no console: report in a message box, while the
        // application still exists.
        QMessageBox::critical(nullptr, QStringLiteral("ParticlesPlayground2"),
                              QString::fromStdString(error.what()));
    }
    return 1;
}
} // namespace

int main(int argc, char **argv)
{
    try
    {
        return run(argc, argv);
    }
    catch (...)
    {
        // fputs cannot throw, so no exception can leave main
        std::fputs("ParticlesPlayground2: could not start\n", stderr);
    }
    return 1;
}
