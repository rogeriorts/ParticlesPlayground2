#include <QApplication>
#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <array>
#include <gui/mixed_value_spin_box.h>
#include <vector>

// this include must be the last one
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

// PPG_QT_PLUGIN_DIR is set by tests/CMakeLists.txt

using Catch::Approx;

namespace
{
// Widgets need a QApplication. The "minimal" platform needs no screen: no window opens.
bool use_minimal_platform()
{
    qputenv("QT_QPA_PLATFORM", QByteArray("minimal"));
    QCoreApplication::addLibraryPath(QString::fromUtf8(PPG_QT_PLUGIN_DIR));
    return true;
}

QApplication &application()
{
    static const bool platform_set = use_minimal_platform(); // before the application exists
    (void)platform_set;
    static int argc = 1;
    static std::array<char, 26> name{"test_mixed_value_spin_box"};
    static std::array<char *, 2> argv{name.data(), nullptr};
    static QApplication app(argc, argv.data());
    return app;
}

// Makes the protected stepEnabled() visible to the test
class ProbeSpinBox : public MixedValueSpinBox
{
  public:
    using MixedValueSpinBox::stepEnabled;
};
} // namespace

TEST_CASE("a spin box with one value steps normally")
{
    (void)application();
    ProbeSpinBox spin_box;
    std::vector<double> steps_reported;
    spin_box.set_on_step_while_mixed([&](double step) { steps_reported.push_back(step); });

    spin_box.setValue(1.0);
    spin_box.stepBy(1);
    CHECK(spin_box.value() == Approx(1.1));
    CHECK(steps_reported.empty());
}

TEST_CASE("(several) is never stepped as a value: the step is reported instead")
{
    (void)application();
    ProbeSpinBox spin_box;
    std::vector<double> steps_reported;
    spin_box.set_on_step_while_mixed([&](double step) { steps_reported.push_back(step); });
    int value_changes = 0;
    QObject::connect(&spin_box, &QDoubleSpinBox::valueChanged, [&] { ++value_changes; });

    spin_box.set_mixed();
    REQUIRE(spin_box.is_mixed());
    CHECK(spin_box.text() == QStringLiteral("(several)"));
    value_changes = 0;

    // This was the bug: the arrow stepped the mark (-1e6) and that value was applied
    spin_box.stepBy(1);
    spin_box.stepBy(-3);
    CHECK(spin_box.is_mixed());
    CHECK(value_changes == 0);
    REQUIRE(steps_reported.size() == 2);
    CHECK(steps_reported.at(0) == Approx(0.1));
    CHECK(steps_reported.at(1) == Approx(-0.3));

    // both arrows are usable, although the mark is the minimum
    CHECK((spin_box.stepEnabled() & QAbstractSpinBox::StepDownEnabled) != 0);
    CHECK((spin_box.stepEnabled() & QAbstractSpinBox::StepUpEnabled) != 0);
}

TEST_CASE("typing a value replaces (several)")
{
    (void)application();
    ProbeSpinBox spin_box;
    int value_changes = 0;
    QObject::connect(&spin_box, &QDoubleSpinBox::valueChanged, [&] { ++value_changes; });

    spin_box.set_mixed();
    value_changes = 0;
    spin_box.setValue(2.5);
    CHECK(!spin_box.is_mixed());
    CHECK(value_changes == 1);
    CHECK(spin_box.value() == Approx(2.5));
}
