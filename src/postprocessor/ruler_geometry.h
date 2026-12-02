#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <data/playground_smart_box_definition.h>
#include <string>
#include <vector>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

// The ruler of the domain box: three axes along the edges that start at the lower corner of the
// box (lower_limit), one along x, one along y and one along z. Each axis is cut in `divisions`
// equal parts; every cut has a tick mark and a label with its coordinate, and each axis has a
// title ("x", "y" or "z") just past its end.
//
// Ticks point away from the box: the x ticks point down (-y), the y ticks to -x, and the z
// ticks down and to -x (so the labels at the lower corner, where the three axes meet, do not
// sit on each other).
//
// No text is drawn here: the labels are only positions and strings, so this file can be tested
// without a window. The post processor turns them into text actors.

// Where the text sits relative to its position, as seen on the screen.
enum class LabelAnchor : std::uint8_t
{
    below,    // text centered under the position (x labels)
    left,     // text ending at the position (y and z labels)
    centered, // text centered on the position (axis titles)
};

struct RulerLabel
{
    std::array<double, 3> position{};
    std::string text;
    LabelAnchor anchor{LabelAnchor::centered};
};

struct RulerGeometry
{
    // One two-point line per tick: 3 * (divisions + 1) lines.
    vtkSmartPointer<vtkPolyData> ticks;
    // One label per tick, x axis first, then y, then z, each from the lower to the upper limit.
    std::vector<RulerLabel> tick_labels;
    // "x", "y", "z"
    std::vector<RulerLabel> axis_titles;
};

// Length of the tick marks, as a fraction of the largest dimension of the box.
constexpr double ruler_tick_fraction = 0.03;

// Throws std::invalid_argument if the box is not defined or divisions is less than 1.
[[nodiscard]] RulerGeometry make_ruler_geometry(const PlaygroundSmartBoxDefinition &box,
                                                int divisions);

// Text of a coordinate on the ruler: up to 6 significant digits, no trailing zeros, and 0 for
// values that are only rounding noise next to the tick spacing (e.g. 1e-17 shows as "0").
[[nodiscard]] std::string ruler_label_text(double value, double spacing);

// --- keeping the labels readable ---------------------------------------------------------
//
// Seen from some angles an axis is short on the screen and its labels would cover each other.
// Before each frame the post processor hides the labels that would overlap a label already
// shown; the tick marks are always drawn. Labels are tried in order of importance:
// ruler_label_priority().

// A rectangle on the screen, in pixels.
struct ScreenRectangle
{
    double left{0.0};
    double right{0.0};
    double bottom{0.0};
    double top{0.0};
};

// The screen rectangle of a text of `width` x `height` pixels placed at `x`, `y` with `anchor`.
[[nodiscard]] ScreenRectangle label_rectangle(double x, double y, double width, double height,
                                              LabelAnchor anchor);

// Goes through the rectangles in order and keeps each one that is at least `padding` pixels
// away from every rectangle kept before it. Returns true for the kept ones.
[[nodiscard]] std::vector<bool> keep_labels_apart(const std::vector<ScreenRectangle> &rectangles,
                                                  double padding);

// Order of importance of the tick labels (indices into RulerGeometry::tick_labels): first the
// two ends of each axis (the limits of the box: x, y, then z), then the ticks in between, axis
// by axis from lower to upper.
[[nodiscard]] std::vector<std::size_t> ruler_label_priority(int divisions);
