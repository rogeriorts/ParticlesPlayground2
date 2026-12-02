#pragma once

#include <QDoubleSpinBox>
#include <functional>

// A spin box for one setting of several selected items. When their values differ it shows
// "(several)": it then holds its minimum value as a mark, which must never be used as a value.
//
//   - Typing a number: the value changes (valueChanged), to be set in every item.
//   - An arrow, the mouse wheel or the Up/Down keys while it shows "(several)": the value does
//     NOT change; the step is reported instead (on_step_while_mixed), so that each item moves by
//     one step from its own value.
//   - Otherwise it is a normal QDoubleSpinBox.
class MixedValueSpinBox : public QDoubleSpinBox
{
  public:
    static constexpr double limit = 1.0e6;

    explicit MixedValueSpinBox(QWidget *parent = nullptr);

    // Shows "(several)".
    void set_mixed();
    // True while it shows "(several)".
    [[nodiscard]] bool is_mixed() const;

    // Called with the signed step (e.g. +0.1 or -0.1) when stepping while it shows "(several)".
    void set_on_step_while_mixed(std::function<void(double)> callback);

    void stepBy(int steps) override;

  protected:
    [[nodiscard]] StepEnabled stepEnabled() const override;

  private:
    std::function<void(double)> on_step_while_mixed;
};
