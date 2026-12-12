#pragma once

#include <data/triangle.h>
#include <filesystem>
#include <vector>

// Reads the triangles of an STL file, binary or ASCII (parse_stl of the original
// ParticlesPlayground reads the binary form only). The coordinates are taken as metres; the
// normals of the file are not kept (the order of the vertices gives the side).
//
// A file is binary when its size is the one its triangle count gives (84 + 50 bytes per
// triangle), also when its header starts with "solid"; otherwise it is read as ASCII, which
// must start with "solid".
//
// Throws std::runtime_error, with the path, if the file cannot be opened, is neither form, is
// cut short, has no triangle or has a coordinate that is not a finite number.
[[nodiscard]] std::vector<Triangle> read_stl_file(const std::filesystem::path &path);
