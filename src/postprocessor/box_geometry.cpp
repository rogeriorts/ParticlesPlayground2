#include <postprocessor/box_geometry.h>

#include <array>
#include <stdexcept>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkPoints.h>
#include <vtkUnsignedCharArray.h>

namespace
{
// Corners of each face, going around the face.
constexpr std::array<std::array<vtkIdType, 4>, 6> face_corners{
    {
        {0, 4, 6, 2}, // x lower
        {1, 3, 7, 5}, // x upper
        {0, 1, 5, 4}, // y lower
        {2, 6, 7, 3}, // y upper
        {0, 2, 3, 1}, // z lower
        {4, 5, 7, 6}, // z upper
    },
};

// The 12 edges: pairs of corners that differ in exactly one coordinate.
constexpr std::array<std::array<vtkIdType, 2>, 12> edge_corners{
    {
        {0, 1},
        {2, 3},
        {4, 5},
        {6, 7}, // along x
        {0, 2},
        {1, 3},
        {4, 6},
        {5, 7}, // along y
        {0, 4},
        {1, 5},
        {2, 6},
        {3, 7}, // along z
    },
};

// Colorblind-friendly palette (Okabe-Ito). Boxes use it in order and then repeat it.
constexpr std::array<std::array<unsigned char, 3>, 8> palette{
    {
        {230, 159, 0},
        {86, 180, 233},
        {0, 158, 115},
        {240, 228, 66},
        {0, 114, 178},
        {213, 94, 0},
        {204, 121, 167},
        {153, 153, 153},
    },
};

vtkSmartPointer<vtkPoints> make_points(const std::vector<PlaygroundSmartBoxDefinition> &boxes)
{
    auto points = vtkSmartPointer<vtkPoints>::New();
    points->SetDataTypeToDouble();
    points->SetNumberOfPoints(static_cast<vtkIdType>(boxes.size()) * box_corners_per_box);

    vtkIdType point_id = 0;
    for (const PlaygroundSmartBoxDefinition &box : boxes)
    {
        const Real3 lower = box.get_box_lower_bounds();
        const Real3 upper = box.get_box_upper_bounds();
        for (unsigned int corner = 0; corner < box_corners_per_box; ++corner)
        {
            points->SetPoint(point_id++, ((corner & 1U) != 0) ? upper.x : lower.x,
                             ((corner & 2U) != 0) ? upper.y : lower.y,
                             ((corner & 4U) != 0) ? upper.z : lower.z);
        }
    }
    return points;
}
} // namespace

BoxGeometry make_box_geometry(const std::vector<PlaygroundSmartBoxDefinition> &boxes,
                              const std::vector<std::size_t> &color_numbers)
{
    if (!color_numbers.empty() && color_numbers.size() != boxes.size())
    {
        throw std::invalid_argument("make_box_geometry: one color number per box is needed");
    }
    const auto box_count = static_cast<vtkIdType>(boxes.size());
    const auto points = make_points(boxes);

    // Faces: allocate the exact size once, then fill.
    auto const face_cells = vtkSmartPointer<vtkCellArray>::New();
    face_cells->AllocateExact(box_count * box_faces_per_box, box_count * box_faces_per_box * 4);
    auto const face_colors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    face_colors->SetName("colors");
    face_colors->SetNumberOfComponents(3);
    face_colors->SetNumberOfTuples(box_count * box_faces_per_box);

    // Edges
    auto const edge_cells = vtkSmartPointer<vtkCellArray>::New();
    edge_cells->AllocateExact(box_count * box_edges_per_box, box_count * box_edges_per_box * 2);

    vtkIdType face_id = 0;
    for (vtkIdType box = 0; box < box_count; ++box)
    {
        const vtkIdType first_point = box * box_corners_per_box;
        const auto box_number = static_cast<std::size_t>(box);
        const std::size_t color_number =
            color_numbers.empty() ? box_number : color_numbers.at(box_number);
        const auto &color = palette.at(color_number % palette.size());

        for (const auto &face : face_corners)
        {
            face_cells->InsertNextCell(4);
            for (const vtkIdType corner : face)
            {
                face_cells->InsertCellPoint(first_point + corner);
            }
            face_colors->SetTuple3(face_id++, color.at(0), color.at(1), color.at(2));
        }

        for (const auto &edge : edge_corners)
        {
            edge_cells->InsertNextCell(2);
            for (const vtkIdType corner : edge)
            {
                edge_cells->InsertCellPoint(first_point + corner);
            }
        }
    }

    BoxGeometry geometry;
    geometry.faces = vtkSmartPointer<vtkPolyData>::New();
    geometry.faces->SetPoints(points);
    geometry.faces->SetPolys(face_cells);
    geometry.faces->GetCellData()->SetScalars(face_colors);

    geometry.edges = vtkSmartPointer<vtkPolyData>::New();
    geometry.edges->SetPoints(points); // the same points, not a copy
    geometry.edges->SetLines(edge_cells);
    return geometry;
}
