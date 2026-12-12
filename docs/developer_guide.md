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
├── scripts/              setup.ps1 (environment), lint.ps1 (code quality), check_docs.ps1,
│                         take_manual_screenshots.ps1 (pictures of the window for the manual)
├── .clang-tidy           static analysis rules (C++ Core Guidelines)
├── .clang-format         formatting rules
├── src/
│   ├── gpu_check.cu      toolchain smoke test (runs a tiny kernel)
│   ├── data/             basic types (Real3, boxes, triangles, geometries...) and quantities.h
│   ├── configuration/    the configuration file in memory: read, edit, write (ppg_configuration)
│   ├── kernels/          the steps that run on the CPU and the GPU (ppg_kernels)
│   ├── solver/           the solver library (ppg_solver)
│   ├── postprocessor/    VTK 3D view: library (ppg_postprocessor_lib) and ppg_postprocessor.exe
│   └── gui/              Qt window ppg_gui.exe (ppg_gui_core: UI logic without Qt)
├── examples/             starting-point configuration files (a test checks they all load; never test data)
├── tests/                one .cpp per test, registered in tests/CMakeLists.txt;
│                         tests/<test name>/ holds the files that test reads
├── tmp/                  scratch copies to open in the window (ignored by git)
└── docs/                 this guide and the user manual (images/: screenshots of the window)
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
10. **An index into an array is named `<item>_id`** (not checked by
    clang-tidy): `particle_id`, `pair_id`, `cell_id`, and `home_id` / `near_id`
    for the two particles of a pair. The bare name (`particle`, `pair`, `cell`)
    is kept for the object itself, so `pair_id` is a number and `pair` a
    `NeighborsPair`:

    ```cpp
    const NeighborsPair pair = bag.get<Quantity::particle_neighbors>()[pair_id];
    const Real3 position = bag.get<Quantity::particle_positions>()[pair.home_id];
    ```

    The parameter of a step (`apply(std::size_t particle_id, ...)`) follows the
    same rule, as do the helpers that take an index (`DataBag::is_active`).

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

Current dependencies: `nlohmann-json` (json), `catch2` (tests), `hdf5` with its
`cpp` feature (the output files; linked as `${PPG_HDF5_CPP}`), `vtk` with its
`qt` feature (3D) and `qtbase` (user interface). The solver also links the CUDA
runtime (`CUDA::cudart_static`) for the GPU memory of the memory manager.

## 4. How the solver works

The central class is `ParticlesPlaygroundSolver`
(`src/solver/particles_playground_solver.h`). It is the heart of the software:
every feature will be reached through it.

It has three jobs: **read the configuration file**, **initialize** the
simulation (create the particles of the volumetric sources) and **run** it. It
holds:

| Private attribute | Getter | From json |
|---|---|---|
| `project_name` (`std::string`) | `get_project_name()` | `"project_name"` (required) |
| `box_regions` (`std::vector<PlaygroundSmartBoxDefinition>`) | `get_box_regions()` | `"box_regions"` (optional list) |
| `domain` (`PlaygroundSmartBoxDefinition`) | `has_domain()`, `get_domain()` | `"domain"` (optional): `"box_region"`, the name of a box in `box_regions` |

The ruler divisions of the domain (`"domain"` > `"visualization_settings"` >
`"ruler_divisions"`) are only used to draw, so the solver does not hold them: they stay in
`ParticlesPlaygroundConfiguration` and the post processor reads them from there.

All attributes are private. Outside code reads them through `const` getters
and changes them only through `read_configuration_file(path)`,
`set_configuration(configuration)`, `set_project_folder(folder)`,
`initialize()` and `write_output(time)`. It also keeps a copy of the whole
configuration (`configuration`), its data (`quantities`, a `QuantitiesManager`,
`get_quantities()`), the writer of its results (`io_manager`, a
`PlaygroundIOManager`, `get_io_manager()`), the time of every output written
(`timeset`, `get_timeset()`) and whether it is initialized
(`is_initialized()`); `set_configuration` empties the quantities and the
timeset (the files stay). The solver is not copyable: it owns CPU and GPU
memory.

### The data managers (`src/solver/`)

The data of a simulation lives in three classes, based on the original
ParticlesPlayground's `MemoryManager`, `QuantitiesManager` and
`PlaygroundIOManager`:

| Class | Knows | Does |
|---|---|---|
| `MemoryManager` (`memory_manager.h`) | numbered **records**, each in a numbered **scope**, nothing of their meaning | owns each record's CPU copy (`std::vector<std::byte>`) and GPU copy (`cudaMalloc`, freed by `GpuMemory`), moves them (`copy_to_gpu`, `copy_to_cpu`), and keeps the **data bag** (`get_data_addresses(run_mode)`): the address of every record, by record number, on the CPU or as a device array on the GPU |
| `QuantitiesManager` (`quantities_manager.h`) | the **quantities** of `quantity_table` (`quantities.h`): name, scope, type, saved on disk | enables a quantity (`enable_quantity<T>`, zeros) or copies a helper array into it (`enable_quantity_and_copy_from_source<T>`), checks `T` and the size, hands typed arrays (`get_quantity<T>`) and the data bag (`get_data_bag`); `resize_scope`, `require_on`, `make_available_on` (below) |
| `PlaygroundIOManager` (`io_manager.h`) | the files of a project folder | writes and reads `outputs/output<index>.h5` from/into a `QuantitiesManager`, and `outputs/timeset.h5` |

`RunMode` (`cpu`, `gpu`) says on which side data is. A record's scope gives its
length: every record of a scope has `get_scope_size(scope)` entries (e.g. one
per particle for `PARTICLE_DATA`), so the scope size is set before the
quantities are enabled.

**Quantities.** `Quantity` and `QuantityScope` are enums; `quantity_table` has
one row per quantity, in the order of the enum (a `static_assert` checks it),
with the names of the original (they are also the group and dataset names of
the files). The scopes are `PARTICLE_DATA` (one entry per particle),
`GRID_DATA` (per cell of the neighbor search grid), `PARTICLE_NEIGHBORS_DATA`
(per pair of neighbors, with room for at least all of them),
`PARTICLE_GROUP_DATA` (per particle group, in the order of `particle_groups`),
`TRIANGLE_DATA` (per triangle of the geometries) and `VERTEX_DATA` (per vertex
of those triangles).

| Quantity | Type | Scope | Saved | Meaning |
|---|---|---|---|---|
| `PARTICLE_POSITIONS` | `Real3` | particle | yes | m |
| `PARTICLE_SIZES` | `Real` | particle | yes | m, the size of the group |
| `PARTICLE_GROUP_IDS` | `int16` | particle | yes | as the original's `short` |
| `PARTICLE_VELOCITIES` | `Real3` | particle | yes | m/s |
| `PARTICLE_IS_ACTIVE` | `bool` | particle | yes | false once it left the domain (the original's `PARTICLES_IS_ACTIVE_FLAG`) |
| `NUMBER_OF_NEIGHBORS` | `int32` | particle | yes | all its neighbors |
| `PARTICLE_CALCULATED_DENSITIES` | `Real` | particle | yes | kg/m³ |
| `SPH_KERNEL_SUM` | `Real` | particle | no | 1/m³ |
| `PARTICLE_NEIGHBORS_COUNT` | `int32` | particle | no | pairs the particle is home of |
| `INDEX_OF_FIRST_PARTICLE_NEIGHBOR` | `int32` | particle | no | where its pairs start |
| `PARTICLE_CELL_INDEX` | `int32` | particle | no | its cell, -1 if removed |
| `GRID_TO_PARTICLE_MAPPER` | `int32` | particle | no | the active particles sorted by cell |
| `GRID_CELL_PARTICLE_COUNTS` | `int32` | grid | no | particles of the cell |
| `GRID_CELL_FIRST_PARTICLE` | `int32` | grid | no | where they start in the mapper |
| `PARTICLE_NEIGHBORS` | `NeighborsPair` | pairs | no | `home_id`, `near_id` (`data/neighbors_pair.h`) |
| `PARTICLE_GROUP_SMOOTHING_LENGTHS` | `Real` | group | no | m, kernel factor × size |
| `PARTICLE_GROUP_MASSES` | `Real` | group | no | kg, material density × size³ |
| `TRIANGLES` | `int3` | triangle | yes | the ids of its three vertices |
| `VERTEX_COORDINATES` | `Real3` | vertex | yes | m |

Only saved quantities of the particles can color them (`can_color_particles`).

`index_of(quantity)` is both its record number and its index in the data bag.
To add a quantity: add it to `Quantity`, give it its row, and enable it where
it is made; writing and reading the files need no change. A new C++ type also
needs a `QuantityDataType`, its `data_type_of` / `CppTypeOf` and its HDF5 type.

**Managing them from the solver.** `resize_scope(scope, count)` gives every
record of a scope the new size on each side it is on, filled with zeros (the
data is not kept; the original's `reallocate_whole_scope_data`).
`require_on(quantity, run_mode, user)` throws `std::logic_error`
("`<user>: <NAME> is not on the CPU`") unless the quantity has data on that
side, for what a step reads. `make_available_on(quantity, run_mode)` is for
what a step writes: it enables the quantity there with zeros of its own type,
or copies it from the other side, or leaves it.

**For CUDA kernels.** A kernel gets `quantities.get_data_bag(RunMode::gpu)` (one
device pointer), or one array with `get_quantity<T>(quantity, RunMode::gpu)`.
Data made on the CPU goes to the GPU with `copy_quantity_to_gpu`; the GPU data
bag is re-sent to the device the next time it is asked for after a GPU copy was
created or freed.

The steps do not index the bag by hand: they receive a `DataBag`
(`kernels/data_bag.h`, a slim version of the original's `DataBagHandler`) by
value.

- `bag.get<Quantity::x>()` returns the array, typed from `quantity_table`
  (`QuantityType<quantity>`), so a wrong type does not compile.
- For one particle: `is_active`, `group_of`, `smoothing_length_of`, `mass_of`.
- For a pair of neighbors: `get_pair<Quantity::x>(pair)` (a `Pair<T>{home,
  neighbor}`; not `near`, which `<windows.h>` defines as a macro),
  `mean_smoothing_length(pair)` and `distance(pair)`.
- `atomic_add(value, increment)` (outside the class) is `atomicAdd` on the GPU
  and a plain add on the CPU, and returns the old value.

Unlike the original's handler it holds no physics (that stays in the steps), it
reads only the value needed (the per-group arrays, not a whole group or
material struct per particle), and the constants of a step (timestep, kernel
type) are arguments of the step, not entries of the bag.

**Differences from the original, on purpose:** a record always owns its memory
(the original could point a record at a caller's array, which could be freed
first); `get_data<T>` checks `T` against the registered type; memory is freed by
RAII; CUDA errors throw with CUDA's message; the quantities are one table
instead of an enum, a name list, a lookup map and a "saved" array; HDF5 is only
in the IO manager (the quantities manager has no HDF5 types, so kernel code
does not need HDF5). Not ported yet: resizing a scope with its data, the memory
pool of temporary arrays (`request_memory_pool_array`).

**The files.** `PlaygroundIOManager::set_project_folder(folder, IOMode)` (write:
creates `folder/outputs`; read: it must exist). `write_output(quantities,
index)` writes `output<index>.h5`: per scope a group (`PARTICLE_DATA`), per
enabled quantity saved on disk a dataset of its type (`Real3` as the compound
`x`, `y`, `z` of the original's `get_real3_hdf5_type`; `int16` as
`NATIVE_INT16`; `int32` as `NATIVE_INT32`; `NeighborsPair` as a compound
`home_id`, `near_id`; `int3` as a compound `x`, `y`, `z`; `bool` as
`NATIVE_INT8`, 0 or 1, since HDF5 has no bool: signed
so that any integer dataset of another program converts to a byte that is 0
only for 0, and the bytes read are then made 0 or 1, the only valid `bool`
values), from the CPU copy (a quantity only on the GPU is refused: copy
it first). `read_output(index, quantities)` resets the manager, takes each
scope's size from its datasets (all must have the same length;
`PARTICLE_DATA/PARTICLE_POSITIONS` is mandatory, as in the original's
`load_from_file`), and enables and reads every quantity found, on the CPU.
`write_timeset(times)` / `read_timeset()` handle `timeset.h5`: the dataset
`timeset`, entry *i* = the time of `output<i>.h5`, in s, rewritten whole at
each output as in the original. File names go to HDF5 in UTF-8; every HDF5
error becomes a `std::runtime_error` naming the file and the reason.

### The simulation (`start_simulation`, `src/kernels/`)

`ParticlesPlaygroundSolver::start_simulation(on_output)` follows the
original's `start_simulation`:

1. **Initial data from disk.** `read_timeset()` and `read_output(0, quantities)`
   (a missing file becomes "press Initialize Simulation first"); without
   `PARTICLE_VELOCITIES` the particles start at rest, and without
   `PARTICLE_IS_ACTIVE` every particle is active (the initialization enables
   it with every particle active). The timeset restarts as
   `{ time of output 0 }`, so outputs 1, 2, ... of an earlier run are replaced.
2. **GPU.** In `RunMode::gpu` every enabled quantity is copied to the device
   (`copy_quantity_to_gpu`); the steps get the GPU data bag.
3. **Checks and work arrays, once.** `check_and_prepare_simulation(run_mode)`
   calls `prepare_neighbor_search` and `prepare_particle_densities`: they check
   their input quantities (`std::logic_error`) and limits, and make their arrays.
   The steps that run at each output do not check again; a new step adds its
   `prepare_...` here.
4. **Loop**, while the time is below `simulation_time`:
   - `calculate_timestep(configuration, largest speed, |gravity|)`
     (`solver/timestep.h`: the CFL, viscous and acceleration criteria of the
     original, over every pair of groups with a fluid), then shortened to land
     on the next output time `start + interval × k` and on the end. Output times
     are computed from `k`, never accumulated, and snapped within
     `1e-9 × interval`, so the timeset holds exact multiples;
   - `launch_update_velocities_with_gravity_step` (v += g dt), then
     `launch_update_positions_step` (x += v dt, with the new v: semi-implicit
     Euler), then, when there is a domain,
     `launch_deactivate_particles_outside_domain_step` (`PARTICLE_IS_ACTIVE`
     false for a particle outside the domain box; on a face is inside). Every
     step skips inactive particles, as the original's `movement.cu`, and the
     largest speed counts only active ones (a removed particle would otherwise
     keep the timestep small with the speed it left with). The particles stay in
     the arrays: removing them only clears the flag;
   - at an output time: the neighbor search and the density (both below, on the
     side of the run mode), then the GPU quantities saved on disk back to the
     CPU (`copy_quantity_to_cpu`), then `write_output(time)` (the same routine as
     the initialization: `output<n>.h5` and the whole `timeset.h5`), then
     `on_output(progress)`, which can return false to stop.
5. In GPU mode the quantities come back to the CPU at the end, so
   `get_quantities()` shows the end state on the CPU.

It returns a `SimulationSummary` (steps, outputs written, final time, stopped).

**One implementation for the CPU and the GPU.** The original wrote each step
three times: a `__host__ __device__` core, a `__global__` kernel, a `_cpu`
loop, joined by the `LAUNCH_SOLUTION_STEP` macro. Here a step is a struct with
`__host__ __device__ static void apply(std::size_t particle_id, arguments...)`,
and `launch_for_each_particle<Step>(name, run_mode, count, arguments...)`
(`kernels/for_each_particle.cuh`, a template) runs it in a CUDA kernel of
`threads_per_block` (256) threads per block, or in a loop on the CPU; a CUDA
error throws with the step's name. The same launch runs over particles, cells
or pairs. A step finds its quantities through its `DataBag` (above). The
largest speed is a reduction over the particle indices (it reads the velocity
and the active flag from the data bag): on the GPU `thrust::transform_reduce`
over a `counting_iterator` (thrust comes with CUDA), on the CPU a loop. The kernels are the library `ppg_kernels`
(`src/kernels/`, `.cu` files compiled by nvcc with `--expt-relaxed-constexpr`
so device code can call `index_of`); `kernels/particle_motion.h` is plain C++,
so the solver includes it without CUDA syntax. Lint skips `.cu`/`.cuh` files.
The CPU loop is not parallel yet (the original used OpenMP).

**In the window** (`MainWindow::start_simulation`, the **Start Simulation**
button): a fresh solver gets the configuration of the document and the project
folder, `start_simulation` runs with a callback that writes the progress in
the status bar and repaints (`processEvents(ExcludeUserInputEvents)`; the
Solver buttons are disabled), then the last output of the timeset is read
back from disk into a new `QuantitiesManager` and shown. Tests:
`tests/test_timestep.cpp`, `tests/test_simulation.cpp` (each step and the
whole simulation on the CPU and, when there is a CUDA device, on the GPU, the
two compared; outputs at exact multiples; v = g t; stopping; errors).

### The neighbor search

One grid search serves the SPH particles and the vertices of the triangles,
based on the original's `neighbors_search_sph`. Its steps
(`kernels/neighbor_search.h/.cu`) work on plain arrays (`GridArrays`: cell of
each item, items sorted by cell, count and first place of each cell) and are
templates over a **rule**, passed by value, that says what is searched:
`takes_part(i)`, `position(i)`, `search_distance(i)`, `is_home(i, j)` (which of
the two stores the pair; asked first, it is cheap) and
`is_close(i, j, squared_distance)`.

| Rule | Items | Neighbors | Home of a pair |
|---|---|---|---|
| `ParticleNeighborRule` | active particles | strictly closer than (h1 + h2) / 2 × `support_radius_factor(kernel)` (Wendland 2, quintic 3) | larger smoothing length, or lower index within 0.1% (as the original) |
| `PointDistanceRule` | points | not farther than a radius | lower index |

1. **Grid** (`make_neighbor_grid`, `solver/neighbor_grid.h`): cubic cells of
   the largest reach around the items, enlarged when there would be more than
   max(4096, 4 × items) of them.
2. **Items sorted by cell** with a counting sort: count per cell, exclusive
   scan for where each cell starts, each item placed with an atomic cursor. This
   replaces the original's dense mapper with a maximum of items per cell.
3. **Pairs:** each item counts the pairs it is home of, an exclusive scan gives
   where its pairs start and the total, then they are stored.

**The particles** (`search_particle_neighbors(quantities, run_mode,
kernel_type)`, `solver/neighbor_search.h`): the arrays are quantities, made by
`prepare_neighbor_search` before the first search; the grid and pair scopes
only grow. After the pairs, `NUMBER_OF_NEIGHBORS` gets 1 for both particles of
each. There is one list of neighbors (no boundary or solid particles yet).
Tests: `tests/test_neighbor_search.cpp` (the same pairs as comparing every one,
on CPU and GPU).

**The vertices** (`search_points_within(points, radius)`,
`solver/vertex_search.h`): the same steps with `PointDistanceRule`, on the CPU
and on arrays of its own.

### The density

`calculate_particle_densities(quantities, run_mode, kernel_type,
number_of_pairs)` (`solver/sph_density.h`, steps in `kernels/sph_density.h/.cu`)
is based on the original's `launch_calculate_sph_kernel_sum_step` and
`launch_calculate_density_massoud`, on the pairs of the last search (its
quantities are checked and made by `prepare_particle_densities`):

1. `SPH_KERNEL_SUM` = W(0, h) of each active particle, 0 if removed;
2. for every pair, += W(r, (h1 + h2) / 2) for both particles;
3. `PARTICLE_CALCULATED_DENSITIES` = kernel sum × `PARTICLE_GROUP_MASSES`.

`calculate_kernel(r, h, kernel_type)` (`kernels/sph_kernel_function.h`, host and
device) is the original's kernel in 3D only (the simulations here are 3D), with
q = r / h:

- Wendland C2, support 2 h: 21 / (256 π h³) (2 − q)⁴ (2q + 1);
- quintic spline, support 3 h: 1 / (120 π h³) [(3 − q)⁵ − 6 (2 − q)⁵ +
  15 (1 − q)⁵], each term only while its base is positive.

Both are normalized. The original's 2D Wendland constant (0.108375, where 7/64
is expected) is not ported.

The solver calls the search and the density together
(`search_neighbors_and_calculate_densities`), in `initialize()` (on the CPU) and
before every output, not yet at every step. Tests: `tests/test_sph_density.cpp`
(the kernels integrate to 1; the densities of a brute force sum; about
1000 kg/m³ inside a lattice of water).

### Geometries: triangles from STL files

A `GeometryDefinition` (`data/geometry_definition.h`) has a name, the path of
an STL file (`geometry_file_path` resolves a relative one from the folder of the
configuration file; `geometry_file_text` writes it back) and an optional
maximum edge size.

- **Reading** (`read_stl_file`, `solver/stl_file.h`): binary when the file has
  the size its triangle count gives, otherwise ASCII. Our own reader, so the
  solver needs no VTK; the original's `parse_stl` read binary only. Normals are
  not kept.
- **Refining** (`refine_triangles`, `solver/geometry_import.h`): longest edge
  bisection until no edge exceeds the size (1e-6 relative tolerance, at most
  2 000 000 triangles). Whether an edge is cut depends on the edge only, so the
  mesh stays conforming. `import_geometry` reads and refines, and warns when the
  size is larger than the file's largest edge.
- **Storing** (`store_project_geometries`): a copy of the file and a binary STL
  of the refined triangles in `<project>/geometries/`; files of removed
  geometries are deleted, those of an unreadable one are kept. The window calls
  it after geometry edits and Save, `initialize()` before anything else.
- **In the solver** (`solver/triangle_mesh.h`): `weld_vertices` joins the
  vertices of one geometry that are within 0.1 × its smallest non-zero edge
  (the pairs of `search_points_within`, grouped with union find), numbers them
  in the order they appear and drops triangles with two vertices joined.
  `make_geometry_mesh` puts the geometries one after the other, offsetting the
  vertex ids. `enable_geometry_quantities` fills `TRIANGLES` and
  `VERTEX_COORDINATES`, on the CPU, in `initialize()`; they are saved in every
  output, and go to the GPU with the other quantities.

Tests: `tests/test_geometries.cpp`, `tests/test_triangle_mesh.cpp`.

### Initialization: the particles of the volumetric sources

`initialize()` follows the original's `initialize`. It first stores the
geometries in the project folder (a geometry that cannot be imported stops it):

1. **Helper arrays.** The particles of every volumetric source, in the order of
   the sources, are made on a `ParticleInitializationHelper`
   (`particle_initialization_helper.h`: one `std::vector` per quantity) by
   `fill_volumetric_source(box, seed, spacing, group id, helper)`
   (`volumetric_source_filling.h`): a lattice of spacing = the `size` of the
   source's particle group, through the seed point moved to the global grid of
   the spacing (`floor(seed / spacing) * spacing`, as the original), keeping the
   points at least `filling_face_margin` (0.1) × spacing inside every face. The
   original fills from the seed outwards and checks every new particle against
   its neighbors (slow); here nothing is checked, as asked: a box is convex, so
   the lattice points inside it are counted per axis and generated directly
   (`O(number of particles)`), which gives the same lattice as filling
   outwards. Overlapping sources make overlapping particles.
2. **Register and copy.** `PARTICLE_DATA` gets the number of particles, then
   each helper array is copied into its quantity, on the CPU
   (`enable_quantity_and_copy_from_source`). Every particle is active, and
   `enable_particle_group_quantities` fills the smoothing length and the mass of
   each particle group. Then `enable_geometry_quantities` (above).
3. **Neighbors and density** (above), on the CPU, after
   `check_and_prepare_simulation`.
4. **Output of time zero.** The timeset is emptied and `write_output(0.0)`
   writes `output0.h5` and `timeset.h5` = `{ 0 }`.

`write_output(time)` is the one routine for every output: it appends `time` to
the timeset, writes `output<index>.h5` (index = its position in the timeset)
and the whole `timeset.h5`, and returns the index. It needs a project folder
(`set_project_folder`, else `std::logic_error`). Files of an earlier run with a
higher index are not deleted; `timeset.h5` says which outputs belong to the
run.

**In the window** (`MainWindow::initialize_simulation`, the **Initialize
Simulation** button of the Solver page): a fresh `ParticlesPlaygroundSolver`
gets the configuration of the document and the project folder
`<folder of the configuration file>/<project_name>`, and is initialized. Then a
second `PlaygroundIOManager` opens that folder to read: `read_timeset()` and
`read_output(0, ...)` into a new `QuantitiesManager`, which is what the post
processor draws (`set_particles(quantities)`), so the view always shows what
the files hold. Needs a saved file name (refused with a status message
otherwise); logs the counts, the paths and the timeset; the particles stay in
the view until the next initialization, a new or an opened file. Tests:
`tests/test_memory_manager.cpp` (CPU, and GPU when there is a CUDA device),
`tests/test_quantities_and_outputs.cpp` (quantities, files, timeset,
initialization), `tests/test_volumetric_source_filling.cpp`.

### The configuration model (`src/configuration/`)

`ParticlesPlaygroundConfiguration` is the configuration file **in memory**. It
is the only code that reads or writes the json file, so reading and writing can
never disagree. The solver, the post processor and the user interface all go
through it:

```
 configuration file (.json) ──read_file──▶ ParticlesPlaygroundConfiguration ──write_file──▶ .json
                                                 │      ▲
                                                 │      └── edits (user interface):
                                                 │          set_project_name, add_box_region,
                                                 │          replace_box_region, remove_box_region,
                                                 │          set_domain_name,
                                                 │          set_domain_ruler_divisions,
                                                 │          add/replace/remove_volumetric_source
                                                 ▼
                       ParticlesPlaygroundSolver::set_configuration / PostProcessor::set_configuration
```

**It is always valid.** Every editing method checks the rules and throws
`std::runtime_error` *without changing anything* if a rule would break:

- every box has a non-empty name and a size (a defined geometry);
- box names are unique;
- every geometry has a non-empty name, unique among the geometries, a non-empty
  file and, if set, a maximum edge size greater than 0. That the file can be
  read is checked by who reads it, not by the configuration;
- the domain is empty (no domain) or the name of an existing box;
- the ruler of the domain has from 1 to `max_ruler_divisions` (100) divisions
  (default `default_ruler_divisions`, 10). The value is kept when the domain is
  removed, and written only when there is a domain;
- every material has a non-empty name, unique among **all** the materials
  (fluid and solid, so a name can later refer to any material);
- every particle group has a non-empty name, unique among the groups, a size and
  a kernel factor greater than 0, and the name of an existing material;
- every volumetric source has the name of an existing particle group (renaming a
  group renames it in its sources, removing a group used by a source is
  refused; `remove_items` removes sources before groups);
- every volumetric source has a non-empty name, unique among the sources, the
  name of an existing box region, and (when its seed point is custom) a seed
  point inside that box region (`is_inside`, faces included);
- the global settings (`global_settings` in the file, Global Settings in the
  tree): the gravity (`get_gravity` / `set_gravity`, a `Real3` in m/s²) has
  finite components; the maximum expected velocity
  (`get/set_maximum_expected_velocity`, m/s) is finite and greater than 0; the
  kernel type is a `KernelType` (`data/kernel_type.h`: `wendland`, `quintic`,
  written by `kernel_type_name` and read by `kernel_type_from_name`). Each one is
  optional in the file (defaults: `default_gravity()` (0, -9.81, 0),
  `default_maximum_expected_velocity` 1 m/s, `default_kernel_type` Wendland)
  and all are always written, so a saved file shows the values it uses. A
  top-level `gravity` (where it was before) is refused with a hint;
- the solver settings (`solver` in the file, Solver in the tree): the
  simulation time (`get/set_simulation_time`, s) and the output interval
  (`get/set_output_interval`, s) are finite and greater than 0, and the run
  mode (`get/set_run_mode`) is a `RunMode` (`data/run_mode.h`: `gpu`, `cpu`,
  written by `run_mode_name` and read by `run_mode_from_name`; the same enum
  says on which side a record of the memory manager is). Each one is optional
  (defaults `default_simulation_time` 1 s, `default_output_interval` 0.01 s,
  `default_run_mode` GPU) and all are always written. The initialization makes
  its data on the CPU; `start_simulation` runs where the run mode says. The
  Solver page also has the **Initialize Simulation** and **Start Simulation**
  buttons (`initialize_button`, `start_simulation_button`);
- the particles (`particles` in the file, Particles in the tree) have only
  visualization settings, always written and all in `visualization_defaults()`
  (so a `particles` without one gets it added):
  `particles > visualization_settings > opacity` (`get/set_particles_opacity`,
  from 0 to 1, default `default_particles_opacity` 1), and the coloring,
  `color_by` (`"none"` or the name of a quantity saved on disk) and
  `color_component` (`"magnitude"`, `"x"`, `"y"`, `"z"`), kept together as a
  `ParticleColoring` (`data/particle_coloring.h`: an optional `Quantity` and a
  `ColorComponent`; `get/set_particles_coloring`). `set_particles_coloring`
  normalizes: a scalar quantity, or none, always has `magnitude`.
  `coloring_options()` lists every choice of the window, in order, and
  `coloring_label()` gives its text (`PARTICLE_POSITIONS (x)` ...).
  `quantities.h` is in `src/data/` (not `src/solver/`) so the configuration can
  check the quantity names.

Editing keeps references consistent: renaming a box with `replace_box_region`
moves the domain and the volumetric sources that use it to the new name, and
removing the domain box removes the domain. Two edits are **refused** instead,
because there is no sensible automatic fix: removing a box that a volumetric
source uses, and moving or resizing a box so that a custom seed point of one of
its sources would be outside it. The messages say which source is in the way. `read_file` builds the configuration *with these same
methods*, so a file and an edit are checked by exactly the same code.

**Writing.** `write_file` writes the top-level keys in the fixed order of
`ParticlesPlaygroundConfiguration::top_level_keys()`: `project_name`,
`global_settings`, `box_regions`, `materials`, `particle_groups`, `sources`, `domain`,
`solver`, `particles`. The project tree builds its top-level items from the same list (Project,
Global Settings, Regions, Materials, Particle Groups, Sources, Domain, Solver, Particles), so the file and the tree
can never disagree; a test checks the saved order. `read_file` reads (and
reports, in the session log) the keys in the same order. A new top-level option is
added to that list, where its tree item goes. Inside the keys: inside a box
`name` first; inside the
domain `box_region` then `visualization_settings` with `ruler_divisions`,
always written; each volumetric source `name`, `box_region`, `seed_point`,
written `"center"` or as a point; `sources` only when there is a source),
indented by 4 spaces, using
`nlohmann::ordered_json`. Each box is written in the form it was defined in:
`PlaygroundSmartBoxDefinition::get_definition_mode()` remembers whether the last
setter was `set_center_and_dimensions` or `set_box_bounds`. Numbers are written
with full precision, so a file read and written again gives back exactly the
same values (`test_configuration_edit_and_write` checks this for every file in
`tests/test_configuration_edit_and_write/`).
The file is written to `<name>.tmp` first and then moved over the target, so a
failed save never leaves a half-written configuration file.

### Basic types (`src/data/`)

- **`Real` / `Real3`** (`math_operations.h`) are defined exactly as in the
  original ParticlesPlayground: `Real3` is CUDA's `double3` (or `float3` when
  the CMake option `PPG_SINGLE_PRECISION` is `ON`), so the same type works on
  host and device. Only what we need has been ported so far: the `Real3`
  operators `+`, `-`, `*`, `/`, and `dot_product(a, b)`, `dot_product(a)` (a · a)
  and `norm(a)` (the length, `sqrt(dot_product(a))`), all `__host__ __device__`.
  Use `norm` for every vector length (gravity, speeds, magnitudes), never
  `sqrt(x * x + ...)` by hand. Port more when a feature needs them.
- **`PlaygroundSmartBoxDefinition`** is an axis-aligned box. It is defined with
  `set_center_and_dimensions(center, dimensions)` or
  `set_box_bounds(lower, upper)`, and always keeps center, dimensions, lower
  and upper bounds consistent. Both setters throw `std::runtime_error` for
  non-positive sizes.
- **`MaterialDefinition`** (`material_definition.h`) is a fluid or solid
  material (`MaterialType`, `get_type()`; `is_solid` in the original): name,
  density (the initial density) and, for a fluid, viscosity. SI units. The
  setters check the ranges (> 0) and throw without changing anything; setting
  the viscosity of a solid is a `std::logic_error`. The configuration keeps two
  lists (`get_materials(type)`, written as `fluid_materials` and
  `solid_materials`), `find_material(name)` searches both. Deliberately not
  ported, to keep the materials simple: the Young's modulus and the thermal
  properties (the keys `youngs_modulus` and `thermal_properties` of older files
  are ignored when reading, like any unknown key). The original's material
  interactions (surface tension, contact angle per pair) are not ported yet.
- **`ParticleGroupDefinition`** (`particle_group_definition.h`) is a group of
  SPH particles: name, size (the initial spacing of the original's
  `add_sph_particle_group`), kernel factor (its smoothing factor;
  `get_smoothing_length()` = factor x size) and the **name** of its material
  (fluid or solid). The setters check size > 0 and factor > 0. Renaming a
  material renames it in its groups (`replace_material`); removing a material
  used by a group is refused (`remove_material`), and `remove_items` removes
  the groups before the materials so both can go together. Not ported yet:
  DEM groups (`add_dem_particle_group`) and the primary / secondary phase.
- **`VolumetricSource`** (`volumetric_source.h`) is a name, the **name** of its
  particle group (the particles it creates), the **name** of its
  box region (like the domain, a name and not an index or a pointer, so it never
  dangles), and a seed point: `SeedPointMode::center` (the center of the box,
  it follows the box) or `SeedPointMode::custom` with a point.
  `ParticlesPlaygroundConfiguration::get_seed_point(i)` gives the point in use.
  The rules that need the boxes are checked by the configuration.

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

**Simulation settings and visualization settings (project standard).** Every
setting is one of two kinds:

| Kind | Rule | In the json | In the window |
|---|---|---|---|
| **simulation** | it can change the result of the simulation | directly inside its option | Settings Editor, top group **Simulation Settings** |
| **visualization** | it only changes the 3D view | in a `"visualization_settings"` object inside its option | Settings Editor, bottom group **Visualization Settings** |

When in doubt: if the solver would compute the same thing with any value, it is
a visualization setting. Every visualization setting has a default, so
`visualization_settings` is always optional in the file.

**Options that must have visualization settings, and the validation step.**
`visualization_defaults()` (in `particles_playground_configuration.cpp`) is the
single list of every visualization setting: option, setting and default value
(currently `domain` > `ruler_divisions` = 10, and `particles` > `opacity` = 1.0,
`color_by` = `"none"`, `color_component` = `"magnitude"`).
`ParticlesPlaygroundConfiguration::options_with_visualization_settings()`
returns the options of that list (currently `{"domain", "particles"}`). Right after parsing,
`read_file` runs a **validation step**, `complete_visualization_settings(json)`:
for every option of the list that is in the file, it creates
`visualization_settings` if needed and adds each setting the file leaves out,
at its default value. Options written the wrong way are left alone, so reading
them reports the usual error. The overload
`read_file(path, added_defaults)` returns one line per added setting
(`"domain > visualization_settings > ruler_divisions = 10"`).
`ConfigurationDocument::open` uses it: when something was added the document is
**modified** (so saving writes the defaults into the file) and
`get_added_defaults()` lets the window list them in the status bar. The solver
and the post processor read with the plain `read_file` and never write the file.
A new visualization setting is added to `visualization_defaults()` and nowhere
else for its default. In code: read it with
`read_visualization_settings(option_json, "<option>")`, which also checks it is
an object; a visualization key found next to the simulation settings is refused
with a message that says where it goes (see `ruler_divisions`). In the window,
`make_page(parent, simulation_layout, visualization_layout)` builds the two
groups of a page (pass `nullptr` when the item has no visualization settings).

**Referring to a box by name (the domain).** The domain is an object:
`"domain": { "box_region": "<box name>", "visualization_settings": {
"ruler_divisions": 10 } }`. `box_region` (simulation) selects one of the box
regions; `ruler_divisions` (visualization) is optional. The old form
`"domain": "<box name>"` is refused with a message that shows the new form. An
option with settings of its own is written as an object like this, so new
settings of the domain go inside it (and appear on its page of the Settings
Editor). `read_domain` looks the name up in the boxes that were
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
   └─ ParticlesPlaygroundConfiguration::read_file(path)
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

Steps 1 to 5 build a new configuration object. The solver's own attributes are
assigned only at the very end, so if the file is invalid the solver **keeps the
state it had before the call** (strong exception guarantee).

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

1. Add the **private** attribute, a `const` getter and a validating setter to
   `ParticlesPlaygroundConfiguration`.
2. Add the json key as a constant in `particles_playground_configuration.cpp`
   and to `ParticlesPlaygroundConfiguration::option_keys()`.
3. Read it in `read_file` (use `.at(key)` for required options) **and write it
   in `write_file`**. The round-trip test catches a key that is read but not
   written. **Report it** in the `ConfigurationReadReport` (a `found` line with
   what it holds, `absent` when an optional key is not in the file, and record
   errors with `fail(depth, key, message)`), so the session log shows it.
4. Copy it into the solver in `ParticlesPlaygroundSolver::set_configuration` if
   the solver needs it.
5. Write or extend a test (see section 5; its files go in `tests/<test name>/`),
   and show the option in a starting-point file in `examples/`.
6. Decide its kind: a **simulation** setting, or a **visualization** setting
   (only changes the 3D view), which goes in `visualization_settings` (see
   "Simulation settings and visualization settings"). A visualization setting
   gets its default value in `visualization_defaults()`, which also puts its
   option in the list of options that must have visualization settings.
7. Show it in the window, following the **project tree standard** (section
   "The user interface" below): a new top-level key gets a top-level tree item;
   its contents become children in the tree or settings in the Settings Editor,
   in the group of its kind.
8. Document it in the user manual, writing the key in code format
   (for example `` `center` ``). Explain both ways to set it: in the
   configuration file (json) and in the window (with a screenshot from
   `scripts\take_manual_screenshots.ps1`, see "Screenshots for the manual").

### Playback of the outputs and video (`src/gui/`, `src/postprocessor/`)

The **playback bar** (`MainWindow::build_view_panel`) is a row above the 3D
view: previous, play, stop, next (`QToolButton`s with the text symbols ⏮ ▶ ⏹ ⏭:
the media icons of the Qt style are empty here), the slider (`output_slider`,
one step per output, stretch factor 1 so it takes the room left; its
`valueChanged` shows the output), the list of outputs (`output_combo`) and
**Record**. `show_output` keeps the slider and the list on the output shown
(with their signals blocked).
`refresh_outputs(selected)` reads `timeset.h5` of `project_folder()` (the
folder of the configuration file / `project_name`) into `output_times` and
fills the list; it runs after Initialize Simulation, after Start Simulation,
on New and on Open (Open then shows output 0). `show_output(index)` reads
`output<index>.h5` with a `PlaygroundIOManager` into a new
`QuantitiesManager` and gives it to the post processor (`set_particles`):
every output shown comes from disk. Play is a `QTimer`
(`playback_frame_milliseconds`, 100 ms) that shows the next output on each
tick and stops on the last. `update_playback_controls()` enables the buttons
(nothing while playing, recording or simulating, except Stop while playing).

**Video.** Videos are MP4 (H.264) written by `Mp4Writer`
(`postprocessor/mp4_writer.h`) with **Windows Media Foundation**, the encoder
built into Windows 10 and 11: an `IMFSinkWriter` with an H.264 output stream
(bit rate `bit_rate()`: 0.4 bit per pixel and frame, at least 2 Mbit/s) and an
RGB32 input whose `MF_MT_DEFAULT_STRIDE` is negative, so frames are given
bottom row first, as VTK images are. A frame is width × height × 3 RGB bytes;
the width must be a multiple of 16 and the height even, and the encoder refuses
tiny frames. COM and Media Foundation are started while a file is open
(`MediaFoundationStartup`); a video closed without frames is deleted, as Media
Foundation cannot finish it. Linked: `mfplat mfreadwrite mfuuid ole32`.
The post processor records with `start_recording(path, frames per second)`,
`record_frame()` (renders, reads the back buffer with
`vtkWindowToImageFilter`, cuts it to a multiple of 16 by an even height from
the bottom left, and adds it; the file is opened by the first frame, and every
frame must come from a window of the same size) and `finish_recording()`.
`MainWindow::record_video` asks for the path (`QFileDialog`, `.mp4`), then
shows and records every output, at `video_frames_per_second` (10).

Why not VTK: the vcpkg VTK port builds `vtkFFMPEGWriter` only with its `all`
feature (every module: GDAL, MySQL, Python, MPI...); a self-written Motion JPEG
AVI was shown black by Windows players, and `vtkOggTheoraWriter` (`.ogv`) gave
distorted pictures in players. Tests: `tests/test_video.cpp` reads the files
back with the Media Foundation source reader, as a player would: frame count,
size, brightness, and the picture the right way up.

### The post processor (3D view with VTK)

`ParticlesPlaygroundPostProcessor` (`src/postprocessor/`) reads a configuration
file (`ParticlesPlaygroundConfiguration::read_file`), hands it to a
`ParticlesPlaygroundSolver` and builds a VTK scene from it.
`ppg_postprocessor.exe <configuration.json> [--screenshot image.png]` is a thin
`main` around it. The class has three steps, so each can be tested alone:

```
read_configuration_file(path)   the file is read, then the scene is rebuilt
set_configuration(config)       same, from a configuration in memory (user interface)
        │                       (on error the scene is left as it was)
        ▼
 scene: 2 actors (faces, edges of the boxes that are shown)
        + the ruler of the domain (1 actor for the ticks, 1 text actor per label)
        + the highlight (1 actor) + camera reset to see everything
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

**Particles.** `set_particles(QuantitiesManager)` draws the particles of an
output (the CPU copies of `PARTICLE_POSITIONS` and `PARTICLE_SIZES`; without
sizes every sphere is `default_particle_diameter`; removed particles are drawn
too, where they left the domain, and `get_particle_count()` is the number of
particles) the VTK way for
many copies of one shape: one `vtkPolyData` with a point per particle and a
`"diameter"` point array, one `vtkSphereSource` of diameter 1 (12 × 8 facets),
and one `vtkGlyph3DMapper` (`SetScaleArray("diameter")`, scale by magnitude),
which copies the sphere at every point on the GPU. So 100 000 particles are 1
mapper and 1 actor, not 100 000 sphere sources. Do **not** use one
`vtkSphereSource` plus actor per particle, or `vtkGlyph3D` (which builds every
triangle on the CPU). The actor is built once per `set_particles` and re-added
by `build_scene`, so edits do not rebuild it; only its opacity
(`particles > visualization_settings > opacity`, read in `set_configuration`)
is set again. `clear_particles()`, or quantities without positions, remove it.

**Geometries.** `set_configuration` imports each geometry
(`import_geometry`, relative paths from `set_geometry_folder`), reading a file
again only when its time or the maximum edge size changes, and keeps the error
or warning of each in `get_geometries()`. Each is one actor with the refined
triangles (`geometry_color`, translucent, edges visible;
`set_highlighted_geometries` colors the edges of the selected ones). Tests:
`tests/test_post_processor_geometries.cpp`.

**Coloring the particles.** `set_particles` also copies every enabled quantity
saved on disk into a point array of the same `vtkPolyData`, named after the
quantity (3 components for a `Real3`). `apply_particle_coloring()` (run by
`set_particles` and by `build_scene`, so a new coloring in the configuration
recolors at once) computes the value of each particle into the point array
`"color"` (`color_array_name`): the scalar, or for a vector its magnitude
(√(x² + y² + z²), computed here) or one component. That array is made the
active scalars, the mapper maps it through a `vtkLookupTable` from blue
(`color_low_hue`) to red (`color_high_hue`) over its range (a range of one
value is widened a little), and a horizontal `vtkScalarBarActor` (module
`RenderingAnnotation`) is added in the bottom left corner
(`color_bar_position`, `color_bar_size`) with its numbers below it (black, `%.3g`).
Its label, `coloring_label()`, is a `vtkTextActor` of its own just above the
bar (`get_color_bar_title()`): the title of `vtkScalarBarActor` shares the box of
the numbers and covers them. Solid color, or a quantity the shown particles do
not have, turns the mapper's scalars off and removes the bar and its label
(`get_color_bar()` is then null).
Tests: `tests/test_post_processor_particles.cpp`.

**Looks.** Faces: opacity `face_opacity` (0.3), a color per box from a
colorblind-friendly palette. Edges: black, opaque, `edge_line_width` (3 pixels),
lighting off. The constants are in the class so tests and code agree.

**Transparency.** Several overlapping translucent boxes are only drawn
correctly with *depth peeling*. It needs alpha bit planes and no multisampling
on the render window (`SetAlphaBitPlanes(1)`, `SetMultiSamples(0)`), so
smoothing comes from FXAA instead (`renderer->SetUseFXAA(true)`).

**Which boxes are drawn.** `set_box_visibility(BoxVisibility)`:
`all` (default, `ppg_postprocessor.exe`) or `domain_and_highlighted` (the
window: the domain box always, and the highlighted box while it is
highlighted). In the second mode `set_highlighted_box` rebuilds the scene
(camera kept). `get_shown_boxes()` lists what is drawn. Each box keeps the
palette color of its position in `box_regions` (`make_box_geometry(boxes,
color_numbers)`), so a box has the same color in both modes.

**The ruler of the domain** (`ruler_geometry.h`). `make_ruler_geometry(box,
divisions)` builds, without any window: the tick lines (one `vtkPolyData`,
`3 * (divisions + 1)` lines) along the three edges through the lower corner,
pointing away from the box (x ticks down, y ticks to -x, z ticks down and to
-x, so the three labels at the corner never sit on each other); one
`RulerLabel` (position, text, `LabelAnchor`) per tick; and the axis titles. The
last tick is exactly the upper limit, and `ruler_label_text` prints up to 6
significant digits with rounding noise removed (`0.8000000000000002` gives
`0.8`). The post processor turns each label into a `vtkBillboardTextActor3D`
(always faces the camera, constant size on screen); this needs the VTK module
`RenderingFreeType`.

**Keeping the labels readable.** Labels can cover each other when an edge is
seen almost end on or there are many divisions. The post processor measures
each text once (`vtkTextRenderer::GetBoundingBox`) and, on every frame (an
observer on the renderer's `StartEvent`), projects the labels to the screen and
keeps only the ones at least `ruler_label_padding` pixels from a label kept
before (`keep_labels_apart`), in the order of `ruler_label_priority`: axis
titles, then the two ends of each axis, then the ticks in between. The ticks
are always drawn. The observer is removed in the destructor, because the
renderer can outlive the post processor (the Qt widget holds it too).

**Camera.** `reset_camera()` sets an oblique viewing direction (azimuth 35°,
elevation 25°, view-up `+y`) and then calls `renderer->ResetCamera(bounds)`,
which moves the camera back along that direction until the bounds fit. The
bounds are those of everything drawn **plus all the box regions, also the ones
not drawn**, so selecting a box later in the window never needs a camera move.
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

**Tests.** `tests/test_post_processor_domain_ruler.cpp` covers the ruler
geometry (tick positions, labels, anchors, the exact upper limit, invalid
input), the screen rectangles and `keep_labels_apart`, the label priority, the
ruler in the scene (one text per label, none without a domain), the box
visibility modes and stable colors, the camera framing hidden boxes, and an
off-screen render with 100 divisions where labels are thinned out.
`tests/test_post_processor_boxes.cpp` covers the geometry point by
point, the actor properties (opacity, color, line width), that every corner of
every box is inside the camera frustum (wide and narrow windows, boxes far
apart), the empty and invalid file cases, and an off-screen render whose pixels
are checked (black edges, colored faces, background). The last one needs an
OpenGL context, so it does not run on a machine without a GPU or display.

### The user interface (Qt, `src/gui/`)

`ppg_gui.exe [configuration.json]` is a Qt 6 Widgets application. It has two
layers, so that almost everything is tested without opening a window:

| Layer | Qt? | What it does | Tested by |
|---|---|---|---|
| `ConfigurationDocument` (`ppg_gui_core`) | no | the configuration being edited, its file, the "unsaved changes" flag; new / open / save / save as; add, duplicate, remove and replace boxes with free names (`box`, `box 2`, `<name> copy`) | `test_configuration_document` |
| `MainWindow` (`ppg_gui`) | yes | widgets only: shows the document and turns user actions into document edits | by hand |

**Layout.** Two `QSplitter`s, so every part is resized by dragging a bar:

```
┌──────────────┬────────────────────────┬──────────────────────────┐
│ Project tree │ Settings Editor        │ 3D view                  │  panels_splitter
│  Project     │  (the settings of the  │  (QVTKOpenGLNativeWidget │  (horizontal)
│  Regions     │   selected tree item)  │   + post processor)      │
│    tank      │                        │                          │
│  Domain      │                        │                          │
├──────────────┴────────────────────────┴──────────────────────────┤
│ Session Log                                                      │  main_splitter
└──────────────────────────────────────────────────────────────────┘  (vertical)
```

- Both splitters are `GripSplitter` (`grip_splitter.h`): its bars are a
  `GripHandle`, 8 pixels wide, drawn darker than the window with a row of grip
  dots, and blue while the mouse is over or drags them. The plain Qt bar is drawn
  almost in the background color: users could not find it, and took the thin
  frame lines of the panels for the bars. `setChildrenCollapsible(false)` and
  minimum sizes (constants at the top of `main_window.cpp`) keep every part
  visible. Extra room goes to the 3D view
  (stretch factor) and to the top part rather than the log.
- **Remembered layout.** `restore_layout()` (called by `main` in normal use)
  reads the window geometry, both splitter states and whether the Session Log
  is shown from `QSettings` (`HKEY_CURRENT_USER\Software\ParticlesPlayground2\ppg_gui`);
  `closeEvent` saves them. The `--manual-screenshots` mode does not call it, so
  the pictures always use the default layout. `reset_layout()` (View > Reset
  layout) puts the defaults back.

**The project tree standard.** The tree mirrors the configuration file:

| In the configuration file | In the window |
|---|---|
| a **top-level key** | a **top-level tree item** (`project_name` → Project, `box_regions` → Regions, `domain` → Domain, `sources` → Sources) |
| a **list** inside it (each box of `box_regions`, each source of `sources` > `volumetric_sources`) | **children** of that tree item, added and removed with the right-click menu (and the Edit menu) |
| a **value** (`project_name`, a box's `name`, `center`, ..., `domain`) | a **setting** in the Settings Editor, shown when its tree item is selected |

An item that only holds a list (Regions, Sources) has no settings of its own:
selecting it shows an empty Settings Editor. Regions and Sources are expanded
by default. The tree items are a `TreeNode` (`none`, `project`, `regions`,
`domain`, `box`, `sources`, `source`, `materials`, `fluid_material`,
`solid_material`, `particle_groups`, `particle_group`, `global_settings`, `solver`, `particles`) stored in each
`QTreeWidgetItem`
(`Qt::UserRole`, plus the index of the box or source); `current_selection()`
reads it back as a `TreeSelection` (`node`, `index`). The Settings Editor is a
`QStackedWidget` with one page per kind of item (empty, project, domain, box,
source, material, particle group, global settings);
`refresh_settings_editor()` picks and fills the page. When you add an option,
follow the same standard: a new page (and maybe a new `TreeNode`), filled in
`refresh_settings_editor()`.

**Several items selected.** The tree uses `ExtendedSelection` (`Ctrl`/`Shift`
+click). `selected_items()` lists the selected items in tree order;
`lead_selection()` is the item the Settings Editor is built from (the current
item if selected); `selected_indices(node)` gives the indices of one kind.

- Items of one kind (boxes, or sources): the page shows all of them.
  The coordinate fields are `MixedValueSpinBox` (`mixed_value_spin_box.h`, in
  the `ppg_gui_widgets` library): `show_vectors` calls `set_mixed()` for a
  coordinate that differs, which puts the spin box at its minimum, shown as the
  `specialValueText` "(several)". That minimum is only a **mark, never a value**:
  `stepBy` (arrows, mouse wheel, Up/Down keys) does not step it but reports the
  step to a callback, and the window then moves each item by that step from its
  own value (`shift_box_vector_component`, `shift_sources_seed_point_component`).
  Typing a number replaces the mark and sets that number in all. (A plain
  `QDoubleSpinBox` stepped the mark: one click set every box to about -1e6.) `show_choice` leaves both radio buttons
  unchecked when the choice differs; the combo box shows index -1. The name
  field is disabled (names are unique).
- Each field edits **only its own setting** in every selected item, through
  the document: `set_box_vector_component(boxes, BoxVector, axis, value)`
  (each box keeps its definition mode: the coordinate is changed in the
  description it belongs to, then the box is given back its own form),
  `set_box_definition_mode`, `set_sources_box_region`,
  `set_sources_seed_point_mode`, `set_sources_seed_point_component`,
  `remove_items(boxes, sources)` (sources first, so a box can go with the
  sources that use it). They work on a copy of the configuration
  (`edit_copy`) that replaces it only if every item passed the rules: all or
  nothing, as for one item.
- The window listens to user-only signals for this (`clicked` on radio buttons,
  `activated` on combo boxes, `isModified()` on names), so filling a page never
  counts as an edit; spin boxes keep `valueChanged` with the `refreshing` guard.
  `try_edit(edit, keep_selection = true)` re-selects the same items after the
  edit (`refresh(camera, lead, also_selected)`).
- Items of different kinds: the empty page with a note. The 3D view gets every
  selected box and the box and seed point of every selected source
  (`set_highlighted_boxes`, `set_markers`; the highlight is one actor for all
  the boxes, each marker one sphere).

**Materials in the window.** The fluid materials, then the solid materials, are
the children of Materials (`TreeNode::fluid_material` / `solid_material`, the
index in the list of the kind; `tree_item` adds the number of fluids for a
solid). The material page uses `QLineEdit`s with a `QDoubleValidator` in
scientific notation and the C locale (`make_number_field`), because the values
span many orders of magnitude (1e-3 Pa s to 1e4 kg/m3, and 1e-3 m for a particle
size), which a spin box shows badly; there are no arrows, so a
"(several)" field is just empty with a placeholder (`show_numbers`), and a
value is applied on `editingFinished` only if the user typed (`isModified()`).
The viscosity row is hidden for a solid (`QFormLayout::setRowVisible`). Edits
go through `set_materials_property(type, materials, MaterialProperty, value)`,
all or nothing on a copy like the other multi-item edits.

**Data flow.** Every user action calls `try_edit`, which runs one document edit
and then `refresh()`. `refresh()` rebuilds the box items of the tree (the three
top-level items stay, so Regions keeps its expanded state), fills the Settings
Editor and the 3D view from the document, and selects the tree item the edit
asked for (a `TreeSelection`). The window keeps **no copy**
of the data, so it cannot get out of sync. If an edit throws (a rule of
`ParticlesPlaygroundConfiguration` is broken), the document is unchanged,
`refresh()` puts the widgets back, and the reason is shown in red in the status
bar. While `refresh()` fills widgets, the `refreshing` flag makes the widgets'
change signals do nothing, so filling a field is never taken for a user edit.

**3D view.** The window hosts a `QVTKOpenGLNativeWidget` whose
`vtkGenericOpenGLRenderWindow` is passed to the post processor
(`ParticlesPlaygroundPostProcessor(window)`), so the scene code is the same as
in `ppg_postprocessor.exe`. The window sets
`BoxVisibility::domain_and_highlighted`: only the domain (with its ruler) and
the selected box region are drawn. Edits rebuild the scene with
`CameraUpdate::keep` (the view does not jump); opening a file uses
`CameraUpdate::reset`. The selected box is drawn with `set_highlighted_box`
(thick red edges, drawn in front of the black ones). A selected volumetric
source shows its box region the same way, and its seed point with
`ParticlesPlaygroundPostProcessor::set_marker` (a small sphere in the highlight
color, `marker_size_fraction` of the size of the scene; it needs the VTK module
`FiltersSources`); `show_selection_in_3d()` does both. The Delete action is
shared: its text and what it deletes follow the selection (box region or
volumetric source). Each page of the Settings
Editor has two `QGroupBox`es, **Simulation Settings** and **Visualization
Settings** (see the project standard above). The Domain page has the box region
list in the first and a `QSpinBox` for the ruler divisions in the second (1 to
100, disabled when there is no domain). Depth peeling needs an alpha channel and no
multisampling: `main.cpp` sets that in the default `QSurfaceFormat` *before*
the `QApplication` is created. It also sets `QLocale::setDefault(QLocale::c())`,
so numbers in the window always use a dot (as in the configuration file), not the
decimal comma of the Windows regional settings.

**Build notes.**
- Qt comes from vcpkg (`qtbase` with `widgets`, `gui`, `opengl`), and VTK is built
  with its `qt` feature (`GUISupportQt`). The first build of Qt is very long
  and needs a lot of disk space (have 40 GB or more free). Two vcpkg options are
  set in `VCPKG_INSTALL_OPTIONS` (`CMakePresets.json`):
  - `--clean-after-build` deletes each package's temporary build folder as soon
    as it is built, so the disk does not fill up;
  - `--x-buildtrees-root=C:/vb` compiles in the short folder `C:\vb` instead of
    `.vcpkg\buildtrees`. Qt's build creates files whose full path would
    otherwise be longer than Windows' 260 character limit (the
    `qtdeclarative` build fails with "moc: Cannot create ..."). The folder is
    empty after a build and can be deleted at any time.
- vcpkg copies the Qt DLLs next to the executable, but not Qt's plugins. A
  post-build step in `src/gui/CMakeLists.txt` copies `platforms/` (needed to
  open any window) and `styles/` next to `ppg_gui.exe`.
- `ppg_gui` is a `WIN32` application, so it has no console. Errors are shown
  in message boxes or the status bar, not printed.
- `src/gui/.clang-tidy` turns off `cppcoreguidelines-owning-memory` for this
  folder only: Qt widgets are created with `new` and owned by their parent
  widget, which is the Qt idiom.
- **To try the window, open a copy in `tmp\`** (ignored by git), never a file
  in `examples\` or `tests\` directly, so saving cannot change them:

  ```powershell
  New-Item -ItemType Directory -Force tmp | Out-Null
  Copy-Item examples\03_dam_break_3d.json tmp\
  .\build\release\src\gui\ppg_gui.exe tmp\03_dam_break_3d.json
  ```
- Delete (delete a box region) only works while the project tree has the focus
  (`Qt::WidgetShortcut`), so pressing Delete while typing in a field never
  deletes a box.

**Screenshots for the manual.** The pictures of the window in
`docs/user_manual.md` live in `docs/images/` and are made by
`scripts\take_manual_screenshots.ps1`. It copies `examples\03_dam_break_3d.json`
to `tmp\` and runs `ppg_gui.exe --manual-screenshots docs\images
tmp\03_dam_break_3d.json`: `MainWindow::save_manual_screenshots` selects the
tree items from the code and the window **draws itself** into each picture
(`QWidget::grab`; the right-click menu is drawn on top with `QMenu::grab`), then
the program quits. The PNG files are written with VTK's `vtkPNGWriter`, because
our Qt is built without its png feature. **Never take these pictures with
simulated mouse clicks or a screen capture**: if another window is in front,
the clicks go to that window and its content ends up in the pictures. **After you
change the window, run it again** so the manual shows the window as it is. If
you add a screenshot, add it to the script (not by hand), so all the pictures
can always be made again.

### The session log

What the window did since it was opened, as readable text: the **Session Log**
panel (a `QGroupBox` at the bottom of `main_splitter` with a read-only
`QPlainTextEdit` in a fixed-width font, toggled by View > Session Log) and a log
file per session in
`%LOCALAPPDATA%\ParticlesPlayground2\logs\session_<date>_<time>.log`.

```
read_file(path, report) ──fills──▶ ConfigurationReadReport ──format_read_report()──▶ text
     (src/configuration)            file, file_read,                (src/configuration)
                                    keys (depth, key, status, detail),
                                    added_defaults, error
                                                        │
                    SessionLog (src/gui, no Qt) ◀───────┘
                    session_started / file_opened / event
                         ├── its text (get_text)
                         ├── the log file (appended and flushed at every entry)
                         └── a listener: the Session Log panel of MainWindow
```

- **`ConfigurationReadReport`** (`configuration_read_report.h`) is filled by
  `ParticlesPlaygroundConfiguration::read_file(path, report)` **as it reads**,
  so after an error it still holds every key read before it, then an `error`
  line. Step 1 is opening and parsing the file (`file_read`), step 2 the keys
  in the order of the project tree (status `found`, `not_in_file`, `added`,
  `error`), step 3 the result. A box is described in the form it was written
  (`center (...), dimensions (...)` or `lower_limit (...), upper_limit (...)`).
- **`format_read_report(report)`** aligns the key, status and detail columns
  (the key column fits the longest key, from 24 to 40 characters) and writes
  the three steps. It is plain text, so tests compare it directly.
- **`SessionLog`** (`src/gui/session_log.h`) adds the time (`[14:07:21]`) and a
  header. Its clock is injected, so tests use a fixed time. The window calls
  `start_session_log(true)` at start-up (the `--manual-screenshots` mode passes
  `false`: no log file), then logs every `open_file` (also when it fails, before
  the message box), saves, new configurations, refused edits (`show_error`) and
  the end of the session.
- Tests: `test_configuration_read_report` (data in
  `tests/test_configuration_read_report/`: complete file, missing visualization
  settings, only `project_name`, a bad box, no `project_name`, broken json) and
  `test_session_log`.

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

- Tests of our own Qt widgets (`test_mixed_value_spin_box`) create a
  `QApplication` on Qt's `minimal` platform: no screen is needed and no window
  opens. They load the platform plugin from vcpkg's Qt plugins folder
  (`PPG_QT_PLUGIN_DIR`, set in `tests/CMakeLists.txt`). Test a widget's behavior
  this way rather than by clicking in a window.

- One file per test topic: `tests/test_<topic>.cpp`, for example
  `tests/test_read_configuration_file.cpp`, `tests/test_json_read_box_regions.cpp` and
  `tests/test_json_read_domain.cpp`; `tests/test_configuration_edit_and_write.cpp` covers
  editing and writing.
- Register the file in the `TESTS_LIST` of `tests/CMakeLists.txt`:

  ```cmake
  list(APPEND TESTS_LIST
    test_read_configuration_file
    test_my_new_topic
  )
  ```

  Each `TEST_CASE` then appears as its own entry in `ctest`.
- No `main` is needed. Catch2 provides it through `Catch2::Catch2WithMain`.
- **Files a test reads** (configuration files, ...) live in a folder with the
  name of the test: `tests/<test name>/`, for example
  `tests/test_configuration_document/dam_break_3d.json`. CMake gives each test
  its folder as `PPG_TEST_DATA_DIR`. Most tests need no folder: they build the
  json in code and write it to a temporary folder.
- **Never use `examples/` as test data.** The examples are starting points for
  users and developers and may change at any time. Only `test_examples_are_valid`
  reads them, and it only checks that every example loads.
- Files a test *writes* go to `std::filesystem::temp_directory_path()`, never
  into the source tree.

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
