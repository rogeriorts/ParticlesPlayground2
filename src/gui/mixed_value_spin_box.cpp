#include <gui/mixed_value_spin_box.h>

#include <utility>

namespace
{
constexpr int shown_decimals = 6;
constexpr double arrow_step = 0.1;
} // namespace

MixedValueSpinBox::MixedValueSpinBox(QWidget *parent) : QDoubleSpinBox(parent)
{
    setRange(-limit, limit);
    setDecimals(shown_decimals);
    setSingleStep(arrow_step);
    // Report the value when the user presses Enter, leaves the field or clicks an arrow, not on
    // every key stroke.
    setKeyboardTracking(false);
    // Shown at the minimum: the mark for "the selected items have different values"
    setSpecialValueText(tr("(several)"));
}

void MixedValueSpinBox::set_mixed()
{
    setValue(minimum());
}

bool MixedValueSpinBox::is_mixed() const
{
    return value() == minimum();
}

void MixedValueSpinBox::set_on_step_while_mixed(std::function<void(double)> callback)
{
    on_step_while_mixed = std::move(callback);
}

void MixedValueSpinBox::stepBy(int steps)
{
    if (is_mixed())
    {
        // Never step the mark: report the step, each item moves from its own value
        if (on_step_while_mixed)
        {
            on_step_while_mixed(steps * singleStep());
        }
        return;
    }
    QDoubleSpinBox::stepBy(steps);
}

QAbstractSpinBox::StepEnabled MixedValueSpinBox::stepEnabled() const
{
    if (is_mixed())
    {
        return StepUpEnabled | StepDownEnabled; // at the minimum, but both ways make sense
    }
    return QDoubleSpinBox::stepEnabled();
}
