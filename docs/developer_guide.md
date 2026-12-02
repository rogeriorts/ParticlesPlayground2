# ParticlesPlayground2 — Developer Guide

This guide explains how the project is organised, how the solver works, and
how we write tests. For the user side (the configuration file), see the
[User Manual](user_manual.md).

---

## 1. Overview

ParticlesPlayground2 is an SPH (Smoothed Particle Hydrodynamics) solver written
in C++17 and CUDA. It is a from-scratch rebuild of the older
`ParticlesPlayground` project. We grow it one small, tested piece at a time.

## 2. Setting up the environment

Everything is installed by one script (Windows, PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
```

The script checks the NVIDIA driver, CUDA and MSVC, installs CMake, Ninja and
LLVM (clang-tidy, clang-format) through winget if missing, bootstraps vcpkg
into `.vcpkg/`, then configures, builds, and runs the GPU smoke test, the unit
tests and the lint. It is safe to re-run.

Requirements it expects you to have: an NVIDIA GPU and driver, the CUDA
Toolkit (12.1 is tested), and Visual Studio Build Tools with the
"Desktop development with C++" workload.

### Daily commands

Run these from a terminal that has the MSVC environment (for example the
"x64 Native Tools Command Prompt", or just re-run `setup.ps1`):

```powershell
cmake --preset release          # configure (also installs dependencies)
cmake --build --preset release  # build
ctest --preset release          # run all tests
```

Use `debug` instead of `release` for a debug build (CUDA device debug info
is enabled there).

## 3. Project layout

```
ParticlesPlayground2/
├── CMakeLists.txt        top-level build
├── CMakePresets.json     debug / release presets
├── vcpkg.json            dependency list (versions pinned by the baseline)
├── scripts/              setup.ps1 (environment), lint.ps1 (code quality), check_docs.ps1
├── .clang-tidy           static analysis rules (C++ Core Guidelines)
├── .clang-format         formatting rules
├── src/
│   ├── gpu_check.cu      toolchain smoke test (runs a tiny kernel)
│   ├── data/             basic types: Real / Real3, PlaygroundSmartBoxDefinition
│   ├── solver/           the solver library (ppg_solver)
│   └── postprocessor/    VTK 3D view: library (ppg_postprocessor_lib) and ppg_postprocessor.exe
├── examples/             example configuration files (a test checks they all load)
├── tests/                one .cpp per test, registered in tests/CMakeLists.txt
└── docs/                 this guide and the user manual
```

### Code quality: style and good practices

We follow the **[C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines)**
(Stroustrup and Sutter). They are enforced by tools, not by memory:

| Tool | What it checks | How to run |
|---|---|---|
| MSVC `/W4 /permissive- /WX` | compiler warnings are errors (C++ files; CUDA files are not covered) | every build |
| **clang-tidy** (`.clang-tidy`) | Core Guidelines, const-correctness, naming, modern C++, bugs | `scripts\lint.ps1` |
| **clang-format** (`.clang-format`) | code layout | `scripts\lint.ps1` |

`scripts\lint.ps1` needs a configured build (`cmake --preset release`) and
checks every `.cpp` and `.h` under `src/` and `tests/`. Use
`scripts\lint.ps1 -Fix` to apply the automatic fixes and the formatting, then
review the diff. `.cu` files are skipped because clang-tidy handles CUDA poorly.

The lint also runs automatically in the git pre-commit hook (formatting of
staged files) and in the Claude Code Stop hook (all changed files). A change is
not done until the lint passes.

**The rules that matter most day to day**

1. **Make it `const`.** Variables, parameters and member functions are `const`
   unless they must change (Con.1 to Con.4). clang-tidy reports misses.
2. **Data members are `private`** (C.9, C.131). Expose them with `const`
   getters, and change them with methods that keep the object valid. A plain
   `struct` with no invariant and no methods may have public data.
3. **Initialize everything** where it is declared. Use default member
   initializers (`bool is_defined{false};`).
4. **No raw `new` / `delete`, no `malloc`.** Use `std::vector`, `std::string`,
   `std::unique_ptr` (R.1, R.11). RAII owns every resource.
5. **No C-style casts.** Use `static_cast` and friends.
6. **Prefer `[[nodiscard]]`** on getters and functions whose result must be used.
7. **Strong exception safety.** Do the work on local variables and assign to
   members at the end, as `read_configuration_file` does.
8. **Naming** (checked by clang-tidy): classes `CamelCase`; functions,
   variables, parameters, members and namespaces `snake_case`. Types shared
   with CUDA keep the original names (`Real`, `Real3`).
9. Braces on every `if` / `for` / `while`, even for one line.

**Checks we turned off on purpose** (see `.clang-tidy`): magic numbers (the
physics code is full of legitimate constants), pointer arithmetic, unchecked
`operator[]` (indexing arrays is how SPH code works), and "easily swappable
parameters" (it flags every `(x, y, z)` signature). If you need to silence one
check in one line, use `// NOLINT(check-name)` with a short reason.

### Dependencies

Dependencies are declared in `vcpkg.json` and found in `CMakeLists.txt` with
`find_package`. To add one:

1. Add its vcpkg name to `dependencies` in `vcpkg.json`.
2. Add the matching `find_package(...)` in `CMakeLists.txt`.
3. Link it with `target_link_libraries` where it is used.
4. Re-run `cmake --preset release`.

Current dependencies: `nlohmann-json` (json), `catch2` (tests) and `vtk` (3D
view, post processor only).

## 4. How the solver works

The central class is `ParticlesPlaygroundSolver`
(`src/solver/particles_playground_solver.h`). It is the heart of the software:
every feature will be reached through it.

At this stage it has one job: **read the configuration file**. It currently holds:

| Private attribute | Getter | From json |
|---|---|---|
| `project_name` (`std::string`) | `get_project_name()` | `"project_name"` (required) |
| `box_regions` (`std::vector<PlaygroundSmartBoxDefinition>`) | `get_box_regions()` | `"box_regions"` (optional list) |
| `domain` (`PlaygroundSmartBoxDefinition`) | `has_domain()`, `get_domain()` | `"domain"` (optional): the name of a box in `box_regions` |

All attributes are private. Outside code reads them through `const` getters
and changes them only through methods such as `read_configuration_file`.

### Basic types (`src/data/`)

- **`Real` / `Real3`** (`math_operations.h`) are defined exactly as in the
  original ParticlesPlayground: `Real3` is CUDA's `double3` (or `float3` when
  the CMake option `PPG_SINGLE_PRECISION` is `ON`), so the same type works on
  host and device. Only the `Real3` operators we need (`+`, `-`, `*`, `/`) have
  been ported so far; port more when a feature needs them.
- **`PlaygroundSmartBoxDefinition`** is an axis-aligned box. It is defined with
  `set_center_and_dimensions(center, dimensions)` or
  `set_box_bounds(lower, upper)`, and always keeps center, dimensions, lower
  and upper bounds consistent. Both setters throw `std::runtime_error` for
  non-positive sizes.

In json a `Real3` is an object `{"x": .., "y": .., "z": ..}`. A box region has
a required `name` and uses `center` + `dimensions`, or `lower_limit` +
`upper_limit`; giving both or neither is an error. Errors in a box are reported
with its index, e.g. `box_regions[1]: ...`.

**Box names.** Each box stores its name as a `std::string`
(`PlaygroundSmartBoxDefinition::set_name` / `get_name`). The class itself
accepts any name (an unnamed box is allowed in code), but the configuration
file reader requires `name` to be present, to be text, and not to be empty.
Names must be **unique**: other options refer to a box by its name, so
`read_box_regions` rejects a repeated name and reports both indices
(`box_regions[3]: the name "fluid" is already used by box_regions[1]`).

**Referring to a box by name (the domain).** `"domain": "<box name>"` selects
one of the box regions. `read_domain` looks the name up in the boxes that were
just read (so the order of the keys in the file does not matter) and stores a
**copy** of the box in `domain`, name included. The box also stays in
`box_regions`. A copy is used instead of an index or a pointer into
`box_regions` so it can never dangle when the vector changes. Without the key,
`domain` stays a default box with `get_is_defined() == false`, which is what
`has_domain()` reports. Use the same pattern (a name looked up after all boxes
are read, with an error naming the missing box) for future options that refer
to a box.

### Terminology

- **Configuration file**: the `.json` file the user writes to define a
  simulation. This is the only name we use for it, in code, comments, error
  messages and docs (not "options file" or "project file").
- **Option / key**: one setting in the configuration file, such as
  `project_name` or `box_regions`.

### Workflow

```
 configuration file (.json)
        │
        ▼
 ParticlesPlaygroundSolver::read_configuration_file(path)
        │   1. open the file         → throws std::runtime_error if it fails
        │   2. parse the json        → throws nlohmann::json::parse_error if malformed
        │   3. read each option      → throws nlohmann::json::out_of_range if a
        │                              required key is missing, and
        │                              type_error if the value has a wrong type
        │   4. build each box region → throws std::runtime_error if invalid
        │      or if its name is already used
        │   5. find the domain box   → throws std::runtime_error if no box has that name
        ▼
 solver attributes are filled (project_name, box_regions, domain)
```

Steps 1 to 5 work on local variables. The solver's own attributes are assigned
only at the very end, so if the file is invalid the solver **keeps the state it
had before the call** (strong exception guarantee).

Example of use:

```cpp
#include <solver/particles_playground_solver.h>

ParticlesPlaygroundSolver solver;
solver.read_configuration_file("my_project.json");
// solver.get_project_name() == "my_first_project"
```

### Conventions in the code

- Includes use the `src/` root: `#include <solver/particles_playground_solver.h>`.
- The json library is used only in `.cpp` files, never in headers, so the
  rest of the code does not pay for its compile time.
- Options are required unless stated otherwise. A missing required option is
  an error, not a silent default.
- Whenever an option is added, update the
  [User Manual](user_manual.md) in the same change.

### Adding a new option (checklist)

1. Add the **private** attribute and a `const` getter to `ParticlesPlaygroundSolver`.
2. Add the json key as a constant in `particles_playground_solver.cpp` and to
   `ParticlesPlaygroundSolver::option_keys()`.
3. Read it in `read_configuration_file` (use `.at(key)` for required options,
   `.value(key, default)` for optional ones).
4. Write or extend a test (see section 5).
5. Document it in the user manual, writing the key in code format
   (for example `` `center` ``).

### The post processor (3D view with VTK)

`ParticlesPlaygroundPostProcessor` (`src/postprocessor/`) reads a configuration
file through a `ParticlesPlaygroundSolver` and builds a VTK scene from it.
`ppg_postprocessor.exe <configuration.json> [--screenshot image.png]` is a thin
`main` around it. The class has three steps, so each can be tested alone:

```
read_configuration_file(path)   solver reads the file, then the scene is rebuilt
        │                       (on error the scene is left as it was)
        ▼
 scene: 2 actors (faces, edges) + camera reset to see everything
        │
        ├── show()               opens the window and runs the interaction loop
        └── save_screenshot(png) renders off screen and writes a png
```

**Why it is fast.** `make_box_geometry` (`box_geometry.h`) puts *all* boxes in
two `vtkPolyData` objects: one with all the faces (6 quads per box, one color
per face as cell data) and one with all the edges (12 lines per box). Both
share the same `vtkPoints`. So there are always 2 mappers, 2 actors and 2 draw
calls, whether there is 1 box or 10 000. The cell arrays are allocated at their
exact size (`AllocateExact`), and the mappers are `StaticOn` because the data
never changes after it is built. Do **not** go back to one `vtkCubeSource` plus
mapper plus actor per box.

**Looks.** Faces: opacity `face_opacity` (0.3), a color per box from a
colorblind-friendly palette. Edges: black, opaque, `edge_line_width` (3 pixels),
lighting off. The constants are in the class so tests and code agree.

**Transparency.** Several overlapping translucent boxes are only drawn
correctly with *depth peeling*. It needs alpha bit planes and no multisampling
on the render window (`SetAlphaBitPlanes(1)`, `SetMultiSamples(0)`), so
smoothing comes from FXAA instead (`renderer->SetUseFXAA(true)`).

**Camera.** `reset_camera()` sets an oblique viewing direction (azimuth 35°,
elevation 25°, view-up `+y`) and then calls `renderer->ResetCamera()`, which
moves the camera back along that direction until the bounds of all actors fit.
VTK takes the window aspect ratio into account, so it also works for narrow
windows. If you change what is drawn, keep the camera reset after adding actors.

**VTK build notes.**
- VTK comes from vcpkg with `default-features: false` (no CGNS, NetCDF, SQL...).
  The first build compiles VTK and takes a long time; afterwards it is cached in
  vcpkg's binary cache.
- Every executable that uses VTK rendering must call `ppg_enable_vtk(target)` in
  its `CMakeLists.txt`. It runs `vtk_module_autoinit`, which registers the OpenGL
  render window. Forgetting it gives an error when a `vtkRenderWindow` is
  created.
- Only the post processor links VTK. The solver does not depend on it.

**Tests** (`tests/test_post_processor_boxes.cpp`) cover the geometry point by
point, the actor properties (opacity, color, line width), that every corner of
every box is inside the camera frustum (wide and narrow windows, boxes far
apart), the empty and invalid file cases, and an off-screen render whose pixels
are checked (black edges, colored faces, background). The last one needs an
OpenGL context, so it does not run on a machine without a GPU or display.

### Keeping the docs in sync (automatic checks)

Documentation is checked automatically, in three layers:

| Check | What it catches | Where |
|---|---|---|
| `test_docs_cover_options` | a json key the solver reads that is missing from `docs/user_manual.md` | `ctest` |
| `scripts/check_docs.ps1` as a **git pre-commit hook** | a commit that changes `src/` without changing `docs/` | `.githooks/pre-commit`, enabled by `setup.ps1` |
| same script as a **Claude Code Stop hook** | the AI assistant finishing a task without updating `docs/` | `.claude/settings.json` |

These checks confirm that the docs were *touched*, not that they are
*correct*: review the docs in your diff like you review code. For a change that
really needs no documentation (a pure refactor), bypass the check with
`PPG_SKIP_DOCS_CHECK=1` and explain why in the commit message.

## 5. How we write tests

We use [Catch2 v3](https://github.com/catchorg/Catch2). The rule of the
project is: **no feature without a test**, and the test is written together
with the feature.

### Where tests live

- One file per test topic: `tests/test_<topic>.cpp`, for example
  `tests/test_read_configuration_file.cpp`, `tests/test_json_read_box_regions.cpp` and
  `tests/test_json_read_domain.cpp`.
- Register the file in the `TESTS_LIST` of `tests/CMakeLists.txt`:

  ```cmake
  list(APPEND TESTS_LIST
    test_read_configuration_file
    test_my_new_topic
  )
  ```

  Each `TEST_CASE` then appears as its own entry in `ctest`.
- No `main` is needed. Catch2 provides it through `Catch2::Catch2WithMain`.

### Shape of a test

A test should read like a short story: **prepare, act, check**.

```cpp
#include <solver/particles_playground_solver.h>
// ... other includes ...

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

TEST_CASE("solver reads project_name from a json file")
{
    // 1. Prepare: create the input the test needs
    //    (write a json file in a temporary folder)

    // 2. Act: call the code under test
    ParticlesPlaygroundSolver solver;
    solver.read_configuration_file(json_path);

    // 3. Check
    CHECK(solver.get_project_name() == "my_first_project");
}
```

### Guidelines

- **Name tests as sentences** that say the expected behaviour:
  `"solver throws when the configuration file does not exist"`.
- **Tests create their own input.** A test that needs a json file writes it
  itself, then removes it. Use `std::filesystem::temp_directory_path()` for
  scratch files so the repository stays clean.
- **Use `CHECK` by default.** It reports the failure and keeps going, so you
  see every problem in one run. Use `REQUIRE` only when the rest of the test
  makes no sense after a failure (for example when a pointer must not be null).
- **Test errors too.** Use `CHECK_THROWS_AS(expression, ExceptionType)` to
  verify that bad input is rejected.
- **Floating point:** never compare with `==`. Use
  `CHECK(value == Catch::Approx(expected).epsilon(1e-6))`.
- **Keep tests fast and independent.** Tests must not rely on each other or on
  run order.
- **Test one behaviour per `TEST_CASE`.**

### Running tests

```powershell
ctest --preset release                       # all tests
ctest --preset release -R "project_name"     # tests whose name matches
build\release\tests\test_read_configuration_file.exe   # run one test file directly
```

The executable accepts Catch2 options, e.g. `--list-tests` or `-s` to show
passing checks.

## 6. Git habits

- Small commits that each do one thing, with the test included.
- `.gitignore` keeps generated files out of the repository: build output
  (`build/`, `compile_commands.json`, object files, `.exe`/`.dll`/`.lib`, CUDA
  intermediates), the vcpkg checkout (`.vcpkg/`), simulation results
  (`output/`, `results/`, `*.h5`, `*.vtk`, ...), logs, editor folders
  (`.vscode/`, `.vs/`, `.idea/`) and personal AI settings
  (`.claude/settings.local.json`). Never commit these.
- A small data file that a test really needs can be added on purpose with
  `git add -f <file>`.
- Shared project settings stay tracked: `CMakePresets.json`, `vcpkg.json`,
  `.claude/settings.json` (the hooks), `.clang-tidy`, `.clang-format`.
