#include <postprocessor/ruler_geometry.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <vtkCellArray.h>
#include <vtkPoints.h>

namespace
{
constexpr int axis_count = 3;
constexpr std::array<const char *, axis_count> axis_names{"x", "y", "z"};

// Distance from the axis to a tick label, and to the end of the axis for its title, in tick
// lengths.
constexpr double label_distance_in_ticks = 1.5;
constexpr double title_distance_in_ticks = 3.0;

constexpr int label_digits = 6;
// A value smaller than this fraction of the tick spacing is shown as 0.
constexpr double zero_fraction = 1.0e-9;

// The ticks point away from the box: x down, y left, z down and left (so the labels at the
// lower corner, where the three axes meet, do not cover each other).
constexpr double inverse_sqrt2 = 0.70710678118654752440; // 1 / sqrt(2)
constexpr std::array<std::array<double, 3>, axis_count> tick_directions{
    {
        {0.0, -1.0, 0.0},
        {-1.0, 0.0, 0.0},
        {-inverse_sqrt2, -inverse_sqrt2, 0.0},
    },
};
constexpr std::array<LabelAnchor, axis_count> label_anchors{
    LabelAnchor::below,
    LabelAnchor::left,
    LabelAnchor::left,
};

std::array<double, 3> to_array(const Real3 &v)
{
    return {static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

std::array<double, 3> moved(std::array<double, 3> point, const std::array<double, 3> &direction,
                            double distance)
{
    for (std::size_t c = 0; c < point.size(); ++c)
    {
        point.at(c) += direction.at(c) * distance;
    }
    return point;
}
} // namespace

std::string ruler_label_text(double value, double spacing)
{
    if (std::abs(value) < std::abs(spacing) * zero_fraction)
    {
        value = 0.0; // also turns -0 into 0
    }
    std::ostringstream text;
    text.imbue(std::locale::classic()); // always a dot, as in the configuration file
    text << std::setprecision(label_digits) << value;
    return text.str();
}

ScreenRectangle label_rectangle(double x, double y, double width, double height, LabelAnchor anchor)
{
    switch (anchor)
    {
    case LabelAnchor::below:
        return {x - (width / 2), x + (width / 2), y - height, y};
    case LabelAnchor::left:
        return {x - width, x, y - (height / 2), y + (height / 2)};
    case LabelAnchor::centered:
        break;
    }
    return {x - (width / 2), x + (width / 2), y - (height / 2), y + (height / 2)};
}

std::vector<bool> keep_labels_apart(const std::vector<ScreenRectangle> &rectangles, double padding)
{
    std::vector<bool> kept(rectangles.size(), false);
    std::vector<ScreenRectangle> shown;
    shown.reserve(rectangles.size());
    for (std::size_t i = 0; i < rectangles.size(); ++i)
    {
        const ScreenRectangle &candidate = rectangles.at(i);
        const bool overlaps = std::any_of(shown.begin(), shown.end(),
                                          [&candidate, padding](const ScreenRectangle &other)
                                          {
                                              return candidate.left < other.right + padding &&
                                                     other.left < candidate.right + padding &&
                                                     candidate.bottom < other.top + padding &&
                                                     other.bottom < candidate.top + padding;
                                          });
        if (!overlaps)
        {
            kept.at(i) = true;
            shown.push_back(candidate);
        }
    }
    return kept;
}

std::vector<std::size_t> ruler_label_priority(int divisions)
{
    const auto ticks_per_axis = static_cast<std::size_t>(divisions) + 1;
    std::vector<std::size_t> order;
    order.reserve(axis_count * ticks_per_axis);
    for (std::size_t axis = 0; axis < axis_count; ++axis)
    {
        order.push_back(axis * ticks_per_axis);                        // lower end
        order.push_back((axis * ticks_per_axis) + ticks_per_axis - 1); // upper end
    }
    for (std::size_t axis = 0; axis < axis_count; ++axis)
    {
        for (std::size_t tick = 1; tick + 1 < ticks_per_axis; ++tick)
        {
            order.push_back((axis * ticks_per_axis) + tick);
        }
    }
    return order;
}

RulerGeometry make_ruler_geometry(const PlaygroundSmartBoxDefinition &box, int divisions)
{
    if (!box.get_is_defined())
    {
        throw std::invalid_argument("make_ruler_geometry: the box has no size");
    }
    if (divisions < 1)
    {
        throw std::invalid_argument("make_ruler_geometry: divisions must be at least 1");
    }

    const std::array<double, 3> lower = to_array(box.get_box_lower_bounds());
    const std::array<double, 3> upper = to_array(box.get_box_upper_bounds());
    const std::array<double, 3> size = to_array(box.get_box_dimensions());
    const double tick_length = ruler_tick_fraction * std::max({size.at(0), size.at(1), size.at(2)});
    const auto ticks_per_axis = static_cast<vtkIdType>(divisions) + 1;

    auto const points = vtkSmartPointer<vtkPoints>::New();
    points->SetDataTypeToDouble();
    points->SetNumberOfPoints(axis_count * ticks_per_axis * 2);
    auto const lines = vtkSmartPointer<vtkCellArray>::New();
    lines->AllocateExact(axis_count * ticks_per_axis, axis_count * ticks_per_axis * 2);

    RulerGeometry geometry;
    geometry.tick_labels.reserve(static_cast<std::size_t>(axis_count * ticks_per_axis));

    vtkIdType point_id = 0;
    for (std::size_t axis = 0; axis < axis_count; ++axis)
    {
        const double spacing = size.at(axis) / divisions;
        const std::array<double, 3> &direction = tick_directions.at(axis);
        for (int tick = 0; tick <= divisions; ++tick)
        {
            // The last tick is exactly the upper limit, without rounding error
            std::array<double, 3> base = lower;
            base.at(axis) = tick == divisions ? upper.at(axis) : lower.at(axis) + (tick * spacing);

            const std::array<double, 3> end = moved(base, direction, tick_length);
            points->SetPoint(point_id, base.data());
            points->SetPoint(point_id + 1, end.data());
            lines->InsertNextCell(2);
            lines->InsertCellPoint(point_id);
            lines->InsertCellPoint(point_id + 1);
            point_id += 2;

            geometry.tick_labels.push_back({
                moved(base, direction, tick_length * label_distance_in_ticks),
                ruler_label_text(base.at(axis), spacing),
                label_anchors.at(axis),
            });
        }

        std::array<double, 3> title_position = lower;
        title_position.at(axis) = upper.at(axis) + (tick_length * title_distance_in_ticks);
        geometry.axis_titles.push_back(
            {title_position, axis_names.at(axis), LabelAnchor::centered});
    }

    geometry.ticks = vtkSmartPointer<vtkPolyData>::New();
    geometry.ticks->SetPoints(points);
    geometry.ticks->SetLines(lines);
    return geometry;
}
