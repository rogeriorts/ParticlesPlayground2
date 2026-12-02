#pragma once

#include <cstddef>
#include <data/playground_smart_box_definition.h>
#include <vector>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

// VTK geometry of all box regions, built for speed: no matter how many boxes there are, the
// geometry is only two vtkPolyData objects (so two mappers, two actors and two draw calls),
// and both share the same points.
struct BoxGeometry
{
    // 6 quads per box, with one rgb color per quad (cell data "colors").
    vtkSmartPointer<vtkPolyData> faces;
    // 12 two-point lines per box.
    vtkSmartPointer<vtkPolyData> edges;
};

// Points of box number b are the ids 8*b ... 8*b+7. Corner c (0 to 7) of a box is
//   x = (c & 1) ? upper.x : lower.x
//   y = (c & 2) ? upper.y : lower.y
//   z = (c & 4) ? upper.z : lower.z
constexpr vtkIdType box_corners_per_box = 8;
constexpr vtkIdType box_faces_per_box = 6;
constexpr vtkIdType box_edges_per_box = 12;

// Box number b gets color number color_numbers[b] of the palette. Without color_numbers, box b
// gets color b. Passing the box's position in box_regions keeps each box's color the same when
// only some of the boxes are drawn. Throws std::invalid_argument if color_numbers is given and
// its size is not the number of boxes.
[[nodiscard]] BoxGeometry make_box_geometry(const std::vector<PlaygroundSmartBoxDefinition> &boxes,
                                            const std::vector<std::size_t> &color_numbers = {});
