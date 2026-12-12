# ParticlesPlayground2 — User Manual

This manual explains how to set up a simulation. A simulation is described by a
single **configuration file**: a JSON file. You can make it in two ways, and
this manual shows both for every option:

- **in the ParticlesPlayground2 window** (section 3): you click and type, and
  you see the result in 3D while you edit;
- **by hand, in a text editor**: you write the JSON yourself.

Both ways read and write the same file, so you can switch between them at any
time. As the solver grows, new options will be added here.

> **Status:** the configuration file has these options: `project_name`,
> `global_settings`, `box_regions`, `geometries`, `materials`,
> `particle_groups`, `sources`, `domain`, `solver` and `particles`. The list of
> options below is complete for the current version. So far the particles only
> fall with the gravity: there are no forces between them, and the geometries do
> not stop them yet.

---

## 1. What is a configuration file?

The configuration file is a plain text file, written in
[JSON](https://www.json.org), that holds all the settings of one simulation.
Save it with the extension `.json`, for example `my_project.json`.

If you write it by hand (with Notepad, VS Code, ...), JSON has a few simple
rules:

- The whole file is wrapped in curly braces `{ ... }`.
- Each option is a pair `"key": value`.
- Text values go inside double quotes: `"like this"`.
- Pairs are separated by commas. There is **no comma after the last pair**.
- Keys are case sensitive: `project_name` is not `Project_Name`.
- Decimal numbers use a dot: `1.5`, not `1,5`.

The window follows these rules for you.

## 2. Minimal example

```json
{
    "project_name": "my_first_project"
}
```

This is a complete and valid configuration file. In the window, it is what you
get with **File > New** after you type a name in **Project** (section 4).

## 3. The ParticlesPlayground2 window

Start it from PowerShell **in the project folder**, with or without a file:

```powershell
cd C:\repos\ParticlesPlayground2
.\build\release\src\gui\ppg_gui.exe
.\build\release\src\gui\ppg_gui.exe examples\03_dam_break_3d.json
```

![The window with the project tree, the Settings Editor and the 3D view](images/ui_project.png)

The window has three parts side by side, and the Session Log below them:

| Part | What it is |
|---|---|
| **Project tree** | the contents of the configuration file, as a tree. Click an item to edit it |
| **Settings Editor** | the settings of the item selected in the project tree, in two groups: **Simulation Settings** (top) and **Visualization Settings** (bottom) |
| **Session Log** (bottom) | what happened since the window was opened: each configuration file opened, checked key by key (see "The Session Log" below), saves, and changes that were not applied |
| **3D view** | the **domain** box with its ruler (always), and the **selected box region** with thick red edges. The other box regions are not drawn, so the view stays clear; click one in the project tree to see it. The **geometries** are always drawn (see `geometries`). Above it, the **playback bar** shows the outputs of the simulation (see "Playing the outputs and recording a video" below) |

The **status bar** at the bottom says what happened, and, in red, why a change
was not accepted.

**Playing the outputs and recording a video.** The bar above the 3D view
works with the outputs of the project (the files `output<n>.h5` listed in
`outputs\timeset.h5`, see `solver` in section 4):

| Control | What it does |
|---|---|
| ⏮ **Previous output** | loads the output before the one shown |
| ▶ **Play** | shows the outputs one after the other (one every 0.1 s), up to the last one; from the start when the last one is shown |
| ⏹ **Stop** | stops playing; the output shown stays |
| ⏭ **Next output** | loads the output after the one shown |
| **Slider** | most of the bar: one position per output, from the first (left) to the last (right). Drag it, click it or use the arrow keys: each output it passes is loaded and shown |
| **Output** list | every output of the timeset with its time, for example `3  (t = 0.03 s)`: choose one to load it |
| **Record** | asks where to save a video (an `.mp4` file), then shows every output from the first to the last and records each one as a frame, 10 frames per second |

Each output is **read from disk** when it is shown, so what you see is what
the files hold, with the coloring and opacity of the Particles item. The list
is filled after **Initialize Simulation** (output 0), after **Start
Simulation** (all of them, the last one shown) and when you open a
configuration file whose project folder already has outputs (the first one is
shown). The video records the 3D view as it is on the screen: set the camera,
the coloring and the size of the window first. It is an **MP4** video
(H.264), written with the video encoder built into Windows: the Windows Media
Player, the Films & TV app, VLC and browsers play it. Its width is cut to a
multiple of 16 pixels and its height to an even number (up to 15 columns on
the right and 1 row at the top are left out). While it is recorded (or while
the simulation runs), the bar is disabled and the window takes no clicks.clicks.clicks.

**Changing the size of the parts.** Drag the gray bars with a row of dots
between the parts (they turn blue under the mouse, and the mouse pointer becomes
a double arrow): between the project tree and the Settings Editor,
between the Settings Editor and the 3D view, and above the Session Log. A part
can be made small, but never disappears. The window remembers these sizes, the
size of the window and whether the Session Log is shown, and opens the same way
next time. **View > Reset layout** puts back the starting sizes.

**How the project tree matches the file.** Each option at the top level of the
configuration file is an item of the tree:

| In the configuration file | In the project tree                                                                                          |
| ------------------------- | ------------------------------------------------------------------------------------------------------------ |
| `project_name`            | **Project**                                                                                                  |
| `global_settings`         | **Global Settings**                                                                                          |
| `box_regions`             | **Regions**. Each box region is a child of Regions, shown with its name. The domain box is marked "(domain)" |
| `geometries`              | **Geometries**. Each geometry (an STL file) is a child of Geometries, shown with its name                    |
| `materials`               | **Materials**. Each material is a child of Materials, shown with its name and its kind, e.g. "water (fluid)" |
| `particle_groups`         | **Particle Groups**. Each particle group is a child of Particle Groups, shown with its name                  |
| `sources`                 | **Sources**. Each volumetric source is a child of Sources, shown with its name                               |
| `domain`                  | **Domain**                                                                                                   |
| `solver`                  | **Solver**                                                                                                   |
| `particles`               | **Particles**                                                                                                |

What is *inside* an option appears either as children in the tree (the box
regions under Regions, the geometries under Geometries, the materials under Materials, the particle groups
under Particle Groups, the volumetric sources under Sources) or as settings in
the Settings Editor (the name and the size of a box region). Regions,
Geometries, Materials, Particle Groups and Sources only hold their children, so when
you click them the Settings Editor is empty. Click the small arrow next to them
to fold or unfold the list; they start unfolded.

**Simulation Settings and Visualization Settings.** Every setting is one of
two kinds, and the Settings Editor shows them in two groups:

| Group | What its settings do | In the configuration file |
|---|---|---|
| **Simulation Settings** (top) | change the **simulation** (for example which box is the domain) | directly inside the option, as before |
| **Visualization Settings** (bottom) | only change what you **see in the 3D view**; the simulation is the same with any value (for example the ruler divisions) | inside a `visualization_settings` object, within the option they belong to |

For example the domain has one setting of each kind:

```json
"domain": {
    "box_region": "tank",
    "visualization_settings": {
        "ruler_divisions": 10
    }
}
```

`visualization_settings` can always be left out: every visualization setting
has a default value. An item without visualization settings shows "This item
has no visualization settings." in that group.

**Options that must have visualization settings.** Some options always have
visualization settings: `domain` and `particles`. When a configuration
file has one of these options but leaves out some of its visualization settings
(or the whole `visualization_settings`), the program **adds them with their
default values** while reading the file, so the option is always complete:

- in the window, the title shows `*` (unsaved changes) and the status bar lists
  what was added, for example
  `domain > visualization_settings > ruler_divisions = 10`. Save the file to
  write them into it. Nothing is written until you save;
- the solver and the 3D viewer use the default values and do not change the
  file.

**How editing works**

- A change is applied when you press **Enter**, leave the field, or click a
  spin box arrow. The 3D view updates at once and the camera stays where you
  put it.
- Numbers use a **dot** as the decimal separator (`1.5`), as in the
  configuration file, even if Windows is set to use a comma.
- A change that would make the configuration invalid is **not applied**. For
  example a name already used by another box region, an empty name, or a
  dimension of 0. The status bar says why in red, and the fields go back to
  the last valid values. The rules are the same as in sections 4 and 5.
- An asterisk `*` in the window title means there are unsaved changes. Closing
  the window, opening another file or starting a new one asks whether to save
  them first.

**Selecting several items.** In the project tree, `Ctrl`+click adds an item to
the selection (or removes it), and `Shift`+click selects all the items between
two. Then:

- **Items of one kind** (only box regions, or only volumetric sources): the
  Settings Editor shows them together, with the number selected in its title.
  A field that has the same value in all of them shows it; a field whose values
  differ shows **(several)**, a list shows nothing, and no "Defined by" or
  "Seed point" choice is marked. **Changing a field changes that field in all
  of them**, and only that field: for example a new dimension y changes the
  dimension y of each box, and each box keeps its other values and the way it
  is defined. The name cannot be changed for several items at once (names must
  be different).
- On a field that shows **(several)**, the arrows (and the mouse wheel and the
  Up/Down keys) **move each item by one step from its own value**: for example
  the up arrow on a center x that differs adds 0.1 to the center x of each box.
  Typing a number sets that number in all of them.
- A change is made in all the selected items or in none: if it would break a
  rule in one of them (for example a dimension of 0, or a seed point outside
  its box), nothing changes and the status bar says why.
- **Items of different kinds** (for example a box region and a volumetric
  source): the Settings Editor shows no settings, only a note. All of them are
  shown in the 3D view.
- **Delete** (the `Delete` key, the right-click menu or the Edit menu) deletes
  all the selected box regions and volumetric sources at once. A box region
  used by a volumetric source can be deleted together with that source.
- The 3D view shows all the selected items: their box regions in red, and the
  seed points of the selected sources.

![Two box regions selected: the values they share, and (several) where they differ](images/ui_multiple_selection.png)

**Menus and shortcuts**

| Menu | Shortcut | What it does |
|---|---|---|
| File > New | `Ctrl+N` | start an empty configuration |
| File > Open... | `Ctrl+O` | open a configuration file |
| File > Save | `Ctrl+S` | save to the current file (asks for a name the first time) |
| File > Save As... | `Ctrl+Shift+S` | save to a new file (`.json` is added if you leave it out) |
| File > Quit | `Ctrl+Q` | close the window |
| Edit > Add box region | `Ctrl+B` | add a box region (also: right-click **Regions**) |
| Edit > Duplicate box region | `Ctrl+D` | copy the selected box region (also: right-click it) |
| Edit > Add STL file... | | add one geometry for each STL file chosen (also: right-click **Geometries**) |
| Edit > Add fluid material, Add solid material | | add a material (also: right-click **Materials**) |
| Edit > Add particle group | | add a particle group (also: right-click **Particle Groups**) |
| Edit > Add volumetric source | | add a volumetric source (also: right-click **Sources**) |
| Edit > Delete box region (or Delete volumetric source, or Delete N selected items) | `Delete` (in the project tree) | delete the selected items: box regions, geometries, materials, particle groups, volumetric sources (also: right-click them) |
| View > Reset camera | `Ctrl+R` | see all the box regions again from the starting angle |
| View > Session Log | | show or hide the Session Log panel |
| View > Reset layout | | back to the starting sizes of the parts, with the Session Log shown |

The mouse controls of the 3D view are the same as in section 7.

**The Session Log.** Every time a configuration file is opened (from the
command line or with File > Open), the window checks it and writes in the
**Session Log** panel, step by step, what it read:

1. **Read the file**: the file exists and is valid JSON.
2. **Check the keys**: one line per key of every item, in the order of the
   project tree, with its status:

   | Status | Meaning |
   |---|---|
   | `found` | the key is in the file; the line shows what it holds |
   | `absent` | an optional key that is not in the file; its default is used (for example no box regions, or no domain) |
   | `ADDED` | a visualization setting missing from the file, added with its default value (section 3, "Options that must have visualization settings") |
   | `ERROR` | the key is wrong; the reading stops there and the line says why (the rules are in section 5) |
3. **Result**: whether the configuration was loaded, which optional keys were
   absent and which settings were added.

Saving, starting a new configuration and changes that are not applied are also
written, one line each, with the time. For example, opening a file that has no
`visualization_settings` in its domain:

```text
══════════════════════════════════════════════════════════════════════════════
 ParticlesPlayground2 session log
 Started   2026-12-02 14:07:21
 Log file  C:\Users\<you>\AppData\Local\ParticlesPlayground2\logs\session_2026-12-02_14-07-21.log
══════════════════════════════════════════════════════════════════════════════

[14:07:21] Open configuration file
           C:\repos\ParticlesPlayground2\tmp\dam_break_3d_old.json
──────────────────────────────────────────────────────────────────────────────
  Step 1  Read the file ........................ ok
  Step 2  Check the keys ....................... ok
          project_name              found    "dam_break_3d"
          box_regions               found    3 box regions
            [0] tank                found    lower_limit (-0.02, -0.02, -0.02), upper_limit (1.62, 0.82, 0.42)
            [1] water column        found    lower_limit (0, 0, 0), upper_limit (0.4, 0.6, 0.4)
            [2] obstacle            found    center (1, 0.1, 0.2), dimensions (0.1, 0.2, 0.1)
          domain                    found
            box_region              found    "tank"
            visualization_settings  ADDED    was missing: added with default values
              ruler_divisions       ADDED    10 (default)
  Step 3  Result
          The configuration was loaded (9 keys checked).
          1 missing visualization setting was added with the default value:
            - domain > visualization_settings > ruler_divisions = 10
          They are not in the file yet: save to write them.
  => Opened.
```

The same text is saved in a log file, one per session, in
`%LOCALAPPDATA%\ParticlesPlayground2\logs` (its full name is at the top of the
log). Hide or show the panel with **View > Session Log**, and drag the bar
above it to make it taller or shorter. If a file cannot be opened, the message
box says why and the Session Log shows up to which key it was read.

**About saved files.** The window writes the top-level keys in one fixed
order, the order of the project tree: `project_name`, `global_settings`,
`box_regions`, `geometries`, `materials`, `particle_groups`, `sources`, `domain`, `solver`, `particles` (Project,
Global Settings, Regions, Geometries, Materials, Particle Groups, Sources, Domain, Solver, Particles). A file written by hand may have
them in any order; it is read the same way, and saved in the fixed order. The
box regions and the volumetric sources keep the order of their lists (the order
of the tree). The file is indented, with each box in the form
you chose. Numbers keep full precision. The fields in the window show 6
decimals: if you edit a box region in the window, its values are saved with
those 6 decimals. A file is saved safely: if saving fails (for example the
folder does not exist), the old file is not damaged.

## 4. Options

### `project_name`

| | |
|---|---|
| **Type** | text (string) |
| **Required** | yes |
| **In the window** | project tree > **Project** > Name |
| **Example** | `"project_name": "dam_break"` |

The name of your project. It is read when the solver loads the file and is
stored in the solver as `project_name`.

**In the window:** click **Project** in the project tree and type the name in
**Name**.

![Project selected: the Settings Editor shows the project name](images/ui_project.png)

**In the configuration file:**

```json
"project_name": "dam_break"
```

Tips for choosing a name:

- Use letters, numbers, `_` and `-`. Avoid spaces and accents, because the
  name may later be used to name folders and files.
- Pick something that tells you what the simulation is, such as
  `dam_break_2D` or `rolling_tire_test`.

### `global_settings`

| | |
|---|---|
| **Type** | a group of settings: `gravity`, `maximum_expected_velocity`, `kernel_type` (all simulation settings) |
| **Required** | no (default: every setting at its default value) |
| **In the window** | project tree > **Global Settings** (the second item, right after Project) > Simulation Settings |
| **Example** | `"global_settings": { "gravity": { "x": 0.0, "y": -9.81, "z": 0.0 }, "maximum_expected_velocity": 1.0, "kernel_type": "wendland" }` |

The settings of the whole simulation, not of one item.

| Setting | Kind | Meaning |
|---|---|---|
| `gravity` | simulation | optional, default `{ "x": 0.0, "y": -9.81, "z": 0.0 }`. The acceleration of gravity, the same for every particle, in m/s². Any finite numbers: for example `{ "x": 0.0, "y": 0.0, "z": -1.62 }` for the Moon with z pointing up, or all zeros for no gravity |
| `maximum_expected_velocity` | simulation | optional, default `1.0`. The highest velocity, in m/s, the particles are expected to reach. Greater than 0. **Not used by the simulation yet**: the timestep uses the largest speed the particles have at that moment |
| `kernel_type` | simulation | optional, default `"wendland"`. The SPH kernel, the function that says how much each neighbor of a particle counts, by its distance: `"wendland"` or `"quintic"` (lower case). It also sets how far the neighbors of a particle are searched (see "Neighbors and density") |

Global Settings has no visualization settings.

**In the window:** click **Global Settings** in the project tree. In
**Simulation Settings**:

- **Gravity (m/s²)**: type its **x**, **y** and **z** (or use the arrows) and
  press Enter or leave the field.
- **Maximum Expected Velocity (m/s)**: type a number and press Enter or leave
  the field; numbers like `1e-3` are accepted.
- **Kernel Type**: choose **Wendland** or **Quintic** in the list.

![Global Settings selected: gravity, maximum expected velocity and kernel type](images/ui_global_settings.png)

**In the configuration file:**

```json
{
    "project_name": "dam_break_3d",
    "global_settings": {
        "gravity": { "x": 0.0, "y": -9.81, "z": 0.0 },
        "maximum_expected_velocity": 1.0,
        "kernel_type": "wendland"
    }
}
```

`global_settings`, or any setting inside it, can be left out: the default is
used. The window always writes all three, right after `project_name` (the fixed
order of the top-level keys), also when they are the defaults, so the saved
file shows the values it uses.

> **Changed:** `gravity` was a top-level key for a short time. It now goes
> inside `global_settings`; a file with a top-level `gravity` is refused with a
> message that says so.

> **From the original ParticlesPlayground:** the kernel types are its
> `WendlandKernel` and `QuinticKernel` (`set_kernel_type`).

### `box_regions`

| | |
|---|---|
| **Type** | list of boxes |
| **Required** | no (default: no boxes) |
| **In the window** | project tree > **Regions** (one child per box region) |

A list of box-shaped regions. Boxes are axis-aligned (their faces are parallel
to the x, y and z axes). Every box has a `name` and is defined in **one of two
ways** (choose one, never both).

**Name (required for every box)**

| Key | Meaning |
|---|---|
| `name` | text that identifies the box, for example `"inlet"`. It must be text, must not be empty, and must be **different from the names of all the other boxes** |

The solver stores this name with the box. Other options refer to a box by its
name (for example `domain`), so two boxes can never have the same name. Names
are case sensitive: `"Tank"` and `"tank"` are different names. Choose names that
tell you what the box is.

**A. By center and dimensions**

| Key | Meaning |
|---|---|
| `center` | the middle point of the box |
| `dimensions` | the full length of the box along x, y and z. All three must be greater than 0 |

**B. By two corners**

| Key           | Meaning                                                                                                        |
| ------------- | -------------------------------------------------------------------------------------------------------------- |
| `lower_limit` | the corner with the smallest x, y and z                                                                        |
| `upper_limit` | the opposite corner with the largest x, y and z. Each coordinate must be greater than the one in `lower_limit` |

Whichever way you use, the solver works out the other values for you.

#### In the window

**Add a box region:** right-click **Regions** in the project tree and choose
**Add box region** (or press `Ctrl+B`). The new box region is a 1 x 1 x 1 cube
at the origin, named `box` (then `box 2`, `box 3`, ...). It appears as a child
of Regions and is selected, ready to edit.

![Right-click Regions to add a box region](images/ui_add_box_region.png)

**Edit a box region:** click it in the project tree. It appears in the 3D view
with thick red edges (box regions that are not selected are not drawn, except
the domain). The Settings Editor shows:

- **Name**: the `name` of the box;
- **Defined by**: *Center and dimensions* (way A) or *Lower and upper limits*
  (way B). Changing it does not move the box: the fields just show the same box
  the other way, and the file will be saved in the way you chose;
- the x, y and z values: **Center** and **Dimensions**, or **Lower limit** and
  **Upper limit**.

![A box region selected: its settings, and its red edges in the 3D view](images/ui_box_region.png)

**Copy or delete a box region:** right-click it and choose **Duplicate box
region** (the copy, named `<name> copy`, comes right after it) or **Delete box
region**. You can also select it and press `Ctrl+D` or `Delete`.

The box regions are kept in the order of the tree; the first one is box 0.
Renaming the domain box keeps it as the domain. Deleting the domain box
removes the domain.

#### In the configuration file

Each box is written between braces, and the boxes are separated by commas
inside square brackets `[ ... ]`. A point or size in 3D (such as `center`) is
written as an object with the three coordinates:

```json
{ "x": 0.0, "y": 0.0, "z": 0.0 }
```

The two boxes below are the same box, written in the two ways:

```json
{ "name": "a", "center": { "x": 1, "y": 0, "z": 0 }, "dimensions": { "x": 2, "y": 2, "z": 2 } }
{ "name": "b", "lower_limit": { "x": 0, "y": -1, "z": -1 }, "upper_limit": { "x": 2, "y": 1, "z": 1 } }
```

Full example with three boxes:

```json
{
    "project_name": "three_boxes",
    "box_regions": [
        {
            "name": "inlet",
            "center":     { "x": 1.0, "y": 2.0, "z": 3.0 },
            "dimensions": { "x": 2.0, "y": 4.0, "z": 6.0 }
        },
        {
            "name": "fluid block",
            "lower_limit": { "x": -1.0, "y": -2.0, "z": -3.0 },
            "upper_limit": { "x":  3.0, "y":  2.0, "z":  1.0 }
        },
        {
            "name": "outlet_3",
            "lower_limit": { "x": -0.5, "y": 0.0, "z": 10.0 },
            "upper_limit": { "x":  0.5, "y": 1.0, "z": 12.0 }
        }
    ]
}
```

The boxes are kept in the same order as in the file (the first one is box 0).

### `geometries`

| | |
|---|---|
| **Type** | list of geometries, each read from an STL file |
| **Required** | no (default: no geometries) |
| **In the window** | project tree > **Geometries** (one child per geometry) |
| **Example** | `"geometries": [ { "name": "open box", "file": "open_box.stl", "maximum_edge_size": 0.1 } ]` |

A geometry is a surface made of triangles, such as a container or an obstacle,
read from an STL file (binary or ASCII; the coordinates are taken as metres).
For now the geometries are shown and given to the solver, but **they do not stop
the particles**: the particles go through them.

| Setting | Kind | Meaning |
|---|---|---|
| `name` | simulation | **required**. Text that identifies the geometry. It must not be empty and must be different from the names of the other geometries |
| `file` | simulation | **required**. The path of the STL file, relative to the folder of the configuration file, or absolute |
| `maximum_edge_size` | simulation | optional, in m, greater than 0. The longest edge the triangles of the simulation can have. Without it, the largest edge of the STL file: the triangles are those of the file |

Geometries have no visualization settings and no quantities to color.

**Maximum edge size.** A triangle with a longer edge is cut in two at the middle
of that edge, again and again, until no edge is longer. Neighboring triangles
are cut at the same points, so no gaps appear. Triangles are only refined, never
merged, so the value cannot be larger than the largest edge of the file: the
window refuses it, and one written by hand is reported in red and not used. A
value that would make more than 2 000 000 triangles is refused.

**In the window:** right-click **Geometries** (or use the **Edit** menu) and
choose **Add STL file...**; several files can be chosen. Each geometry is named
after its file, and its path is written relative to the folder of the
configuration file when the file is inside it (absolute otherwise, and while the
configuration has no file yet). On the page of a geometry, in **Simulation
Settings**:

- **Name**: type it and press Enter or leave the field.
- **STL file**: type a path, or choose a file with **Browse...**.
- **Maximum edge size (m)**: filled with the largest edge of the file when a
  file is added or changed. With several geometries selected it sets all of
  them.

Below the fields, the page says how many triangles the file has, its largest
edge, and how many triangles the simulation has (or, in red, why the file cannot
be read). Right-click a geometry to delete it. **Save As** into another folder
rewrites the relative paths, so they lead to the same files.

The 3D view draws the triangles of the simulation as a translucent gray surface
with their edges, red for the selected geometries.

![The open box selected: name, STL file, maximum edge size, and its triangles in the 3D view](images/ui_geometry.png)

**The files in the project folder.** For each geometry, `geometries\` in the
project folder gets `<name>_original.stl`, a copy of the STL file, and
`<name>_simulation.stl`, the refined triangles. They are written when a geometry
is added or changed, when the configuration is saved, and by **Initialize
Simulation**; opening a configuration writes nothing. The window still reads the
STL file of `file`, not the copy.

**In the solver.** **Initialize Simulation** turns the triangles of the
simulation into a list of vertices and a list of triangles that name three of
them. Vertices of one geometry closer than a tenth of its smallest edge are one
vertex, and a triangle with two of its vertices joined is left out. The Session
Log says how many triangles and vertices there are.

**In the configuration file:**

```json
{
    "project_name": "open_box",
    "geometries": [
        {
            "name": "open box",
            "file": "open_box.stl",
            "maximum_edge_size": 0.1
        }
    ]
}
```

`examples/05_open_box.json` shows the open box of the original
ParticlesPlayground, and `examples/06_water_in_open_box.json` the same box with
about 240 000 water particles.

### `materials`

| | |
|---|---|
| **Type** | a group: `fluid_materials` and `solid_materials`, two lists of materials |
| **Required** | no (default: no materials) |
| **In the window** | project tree > **Materials** (one child per material) |

The materials of the simulation, of two types: **fluid** materials and
**solid** materials. Materials itself has no settings: its materials are its
children in the tree, the fluid ones first. All values are in **SI units**.

Each material has (all simulation settings):

| Key | Type | Meaning |
|---|---|---|
| `name` | both | **required**. Text that identifies the material. It must not be empty and must be different from the names of **all** the other materials, fluid and solid |
| `density` | both | **required**. The density at rest (the initial density), in kg/m³. Greater than 0 |
| `viscosity` | fluid | **required** for a fluid, not allowed for a solid. The dynamic viscosity, in Pa·s (water: 0.001). Greater than 0 |

A solid material has only its name and its density.

#### In the window

**Add a material:** right-click **Materials** in the project tree and choose
**Add fluid material** or **Add solid material** (also in the Edit menu). A new
fluid is named `fluid` (then `fluid 2`, ...) with the values of water (1000
kg/m³, 0.001 Pa·s); a new solid is named `solid` with 2500 kg/m³. In the tree
each material shows its type: "water (fluid)", "walls (solid)".

![Right-click Materials to add a fluid or a solid material](images/ui_add_material.png)

**Edit a material:** click it. The Settings Editor shows its **Name**,
**Density** and, for a fluid, **Viscosity**. Type a number and press Enter (or
leave the field); numbers like `1e-3` are accepted.

![A fluid material selected](images/ui_fluid_material.png)

Several materials **of the same type** can be selected and edited together
(section 3): a value typed in a field is set in all of them; a field whose
values differ is empty and shows "(several)". A fluid and a solid selected
together have no settings in common.

**Delete a material:** right-click it and choose **Delete material**, or
select it and press `Delete`. A material used by a particle group cannot be
deleted alone: delete the group with it, or give the group another material.

#### In the configuration file

```json
"materials": {
    "fluid_materials": [
        { "name": "water", "density": 1000.0, "viscosity": 0.001 }
    ],
    "solid_materials": [
        { "name": "steel", "density": 7850.0 }
    ]
}
```

Either list can be left out. The window writes `materials` after
`box_regions` (the fixed order of the top-level keys), the fluids first.

> **From the original ParticlesPlayground:** the density and the viscosity of
> its `add_fluid_material` / `add_solid_material`. Here every material also has
> a name. Not here (on purpose, to keep the materials simple): the Young's
> modulus of a solid and the thermal properties. A configuration file that
> still has `youngs_modulus` or `thermal_properties` in a material is read
> without them, and they are not written back. The interactions between two
> materials (surface tension, contact angle) are not here yet.

### `particle_groups`

| | |
|---|---|
| **Type** | list of particle groups |
| **Required** | no (default: no particle groups) |
| **In the window** | project tree > **Particle Groups** (one child per particle group) |

A particle group is a set of SPH particles that share a **size**, a **kernel
factor** and a **material**. Particle Groups itself has no settings: its groups
are its children in the tree.

Each particle group has (all simulation settings):

| Key | Meaning |
|---|---|
| `name` | **required**. Text that identifies the group. It must not be empty and must be different from the names of the other particle groups |
| `size` | **required**. The size of the particles, which is also their initial spacing, in m. Greater than 0 |
| `kernel_factor` | **required**. The smoothing length of the SPH kernel divided by the size. Greater than 0; usually from 1.2 to 2. The smoothing length is `kernel_factor` x `size` |
| `material` | **required**. The `name` of one of the materials (fluid or solid), written exactly |

The groups keep their materials valid: renaming a material renames it in its
groups, and a material used by a group cannot be deleted (choose another
material for the group, or delete the group, first).

#### In the window

**Add a particle group:** right-click **Particle Groups** and choose **Add
particle group** (also in the Edit menu). The new group is named `particle
group` (then `particle group 2`, ...), with size 0.01 m, kernel factor 1.3 and
the first material (the fluids first). You need at least one material first.

![Right-click Particle Groups to add a particle group](images/ui_add_particle_group.png)

**Edit a particle group:** click it. The Settings Editor shows its **Name**,
**Size**, **Kernel factor**, the **Smoothing length** that follows from them
(for information) and the **Material** list, where each material shows its
kind. Type a number and press Enter; numbers like `1e-3` are accepted. Several
particle groups can be selected and edited together (section 3).

![A particle group selected](images/ui_particle_group.png)

**Delete a particle group:** right-click it and choose **Delete particle
group**, or select it and press `Delete`. A material can be deleted together
with the groups that use it.

#### In the configuration file

```json
"particle_groups": [
    {
        "name": "water particles",
        "size": 0.01,
        "kernel_factor": 1.3,
        "material": "water"
    },
    {
        "name": "wall particles",
        "size": 0.01,
        "kernel_factor": 1.3,
        "material": "walls"
    }
]
```

The window writes `particle_groups` after `materials` (the fixed order of the
top-level keys).

> **From the original ParticlesPlayground:** `add_sph_particle_group(initial_spacing,
> smoothing_factor, material)`: `size` is the initial spacing and
> `kernel_factor` the smoothing factor. Here a group has a name and refers to
> its material by name. Not here yet: the DEM particle groups (given by a
> radius) and the primary / secondary phase of a fluid group.

### `sources`

| | |
|---|---|
| **Type** | a group: `volumetric_sources`, a list of volumetric sources |
| **Required** | no (default: no sources) |
| **In the window** | project tree > **Sources** (one child per volumetric source) |

The sources of the simulation. For now there is one kind, the **volumetric
source**: a box region of `box_regions`, a **seed point** in it, and the
**particle group** of the particles it creates. Sources
itself has no settings: its volumetric sources are its children in the tree.

Each volumetric source has (all simulation settings):

| Key | Meaning |
|---|---|
| `name` | **required**. Text that identifies the source. It must not be empty and must be different from the names of the other volumetric sources |
| `particle_group` | **required**. The `name` of one of the `particle_groups`, written exactly: the particles of this source have the size, kernel factor and material of that group |
| `box_region` | **required**. The `name` of one of the boxes in `box_regions`, written exactly (upper and lower case letters count) |
| `seed_point` | optional, default `"center"`. Either `"center"`, the center of its box region, or a point `{ "x": ..., "y": ..., "z": ... }` **inside** its box region (a point on a face of the box counts as inside) |

With `"center"` the seed point follows the box when the box is moved or
resized. A custom point stays where it is. The rules keep the sources valid
when you edit the boxes:

- renaming a box region renames it in the sources that use it;
- a box region used by a source cannot be deleted: give the source another box
  region, or delete the source, first;
- a box region cannot be moved or resized so that a custom seed point of one of
  its sources ends up outside it;
- the same for the particle groups: renaming a group renames it in its sources,
  and a group used by a source cannot be deleted (unless the source is deleted
  with it).

#### In the window

**Add a volumetric source:** right-click **Sources** in the project tree and
choose **Add volumetric source** (also in the Edit menu). The new source is
named `source` (then `source 2`, ...), uses the first particle group and the
first box region that is not the domain, and has its seed point at the center.
You need at least one box region and one particle group first.

![Right-click Sources to add a volumetric source](images/ui_add_volumetric_source.png)

**Edit a volumetric source:** click it in the project tree. The Settings
Editor shows its **Name**, the **Particle group** list, the **Box region**
list and the **Seed point**:
*Center of the box region* (the x, y, z fields show the center, grayed) or
*Custom point* (type the x, y, z of the point). Choosing *Custom point* starts
from the center, so you can move the point from there. In the 3D view the box
region of the source has thick red edges and the seed point is a small red
ball.

![A volumetric source selected: its box region and its seed point in red](images/ui_volumetric_source.png)

**Delete a volumetric source:** right-click it and choose **Delete volumetric
source**, or select it and press `Delete`.

#### In the configuration file

```json
"sources": {
    "volumetric_sources": [
        {
            "name": "water",
            "particle_group": "water particles",
            "box_region": "water column",
            "seed_point": "center"
        },
        {
            "name": "jet",
            "particle_group": "water particles",
            "box_region": "tank",
            "seed_point": { "x": 1.2, "y": 0.4, "z": 0.2 }
        }
    ]
}
```

`sources` can be written anywhere in the file by hand. The window writes it
after `box_regions` (the fixed order of the top-level keys), and always writes `seed_point` (as `"center"` when it is the
center).

### `domain`

| | |
|---|---|
| **Type** | a group of settings: `box_region` (simulation) and `visualization_settings` > `ruler_divisions` (visualization) |
| **Required** | no (default: no domain) |
| **In the window** | project tree > **Domain** > Simulation Settings > Box region; Visualization Settings > Ruler divisions |
| **Example** | `"domain": { "box_region": "tank", "visualization_settings": { "ruler_divisions": 10 } }` |

The domain is the region of space where the simulation happens. You define it
in two steps: first describe the box in `box_regions`, then give its name to
the domain. The box stays in `box_regions` too.

**Particles that leave the domain are removed.** During the simulation, after
each step moves the particles, every particle outside the domain box is
removed: its `PARTICLE_IS_ACTIVE` becomes `0` in the outputs and it stops
moving. It stays in the outputs and in the 3D view, where it left the domain:
color the particles by `PARTICLE_IS_ACTIVE` to tell them apart (see
`particles`). A particle exactly on a face of the box is inside. Without a
domain, no particle is removed.

| Setting | Kind | Meaning |
|---|---|---|
| `box_region` | simulation | **required**. The `name` of one of the boxes in `box_regions`. The name must match exactly, including upper and lower case letters |
| `visualization_settings` > `ruler_divisions` | visualization | optional, default `10`. A whole number from 1 to 100: in how many equal parts the ruler of the domain is cut (see below) |

**The ruler.** The domain box is always drawn in 3D with a **ruler** along the
three edges that start at its lower corner (`lower_limit`): one along x, one
along y and one along z. Each edge is cut in `ruler_divisions` equal parts;
each cut has a tick mark and its coordinate, and each edge has its name (`x`,
`y`, `z`) just past its end. For example the tank below goes from x = -0.02 to
x = 1.62; with 10 divisions the x ticks are at -0.02, 0.144, 0.308, ..., 1.62.
When the labels would cover each other on the screen (an edge seen almost end
on, or many divisions), some labels are hidden until you zoom in or turn the
view; the coordinates at the two ends of each edge come first, and all the tick
marks stay drawn.

**In the window:** click **Domain** in the project tree. In **Simulation
Settings**, choose a box region in the **Box region** list, or **(none)** for
no domain; the chosen box region is marked "(domain)" under Regions. In
**Visualization Settings**, set **Ruler divisions** (it can be changed only
when there is a domain).

![Domain selected: choose one of the box regions and the ruler divisions](images/ui_domain.png)

**In the configuration file:**

```json
{
    "project_name": "dam_break_3d",
    "box_regions": [
        {
            "name": "tank",
            "lower_limit": { "x": -0.02, "y": -0.02, "z": -0.02 },
            "upper_limit": { "x":  1.62, "y":  0.82, "z":  0.42 }
        },
        {
            "name": "water column",
            "lower_limit": { "x": 0.0, "y": 0.0, "z": 0.0 },
            "upper_limit": { "x": 0.4, "y": 0.6, "z": 0.4 }
        }
    ],
    "domain": {
        "box_region": "tank",
        "visualization_settings": {
            "ruler_divisions": 10
        }
    }
}
```

The domain can be any of the boxes. By hand, `domain` can be written anywhere in
the file; the window writes it after `sources`, just before `solver` (the fixed order of the top-level keys). `visualization_settings` (or the `ruler_divisions`
inside it) can be left out:

```json
"domain": { "box_region": "tank" }
```

> **Changed:** older files wrote the domain as just a name, `"domain": "tank"`.
> That form is not read anymore; write `"domain": { "box_region": "tank" }`.

### `solver`

| | |
|---|---|
| **Type** | a group of settings: `simulation_time`, `output_interval`, `run_mode` (all simulation settings) |
| **Required** | no (default: every setting at its default value) |
| **In the window** | project tree > **Solver** (after Domain) > Simulation Settings |
| **Example** | `"solver": { "simulation_time": 1.0, "output_interval": 0.01, "run_mode": "gpu" }` |

How the simulation is run.

| Setting | Kind | Meaning |
|---|---|---|
| `simulation_time` | simulation | optional, default `1.0`. How long the simulation runs, in seconds of simulated time (not of computer time). Greater than 0 |
| `output_interval` | simulation | optional, default `0.01`. The simulated time, in seconds, between two outputs of the results: with `1.0` and `0.01`, the results are written 100 times. Greater than 0 |
| `run_mode` | simulation | optional, default `"gpu"`. Where the simulation (Start Simulation) runs: `"gpu"` on the graphics card (CUDA, much faster for many particles) or `"cpu"` on the processor (lower case). The initialization (Initialize Simulation) runs on the CPU either way |

Solver has no visualization settings.

**In the window:** click **Solver** in the project tree. In **Simulation
Settings**:

- **Simulation Time (s)** and **Output Interval (s)**: type a number and press
  Enter or leave the field; numbers like `1e-3` are accepted.
- **Run Mode**: choose **GPU** or **CPU** in the list.
- **Initialize Simulation**: prepares the simulation (see "Initializing the
  simulation" below).
- **Start Simulation**: runs it (see "Running the simulation" below).

![Solver selected: simulation time, output interval, run mode and the Initialize Simulation and Start Simulation buttons](images/ui_solver.png)

**In the configuration file:**

```json
{
    "project_name": "dam_break_3d",
    "solver": {
        "simulation_time": 1.0,
        "output_interval": 0.01,
        "run_mode": "gpu"
    }
}
```

`solver`, or any setting inside it, can be left out: the default is used. The
window always writes all three, after `domain` (the fixed order of the top-level
keys), also when they are the defaults, so the saved file shows the values it
uses.

**Initializing the simulation.** Press **Initialize Simulation** on the Solver
page. The window then:

1. **creates the particles** of every volumetric source, in the order of the
   sources: each source is filled with a regular lattice of particles whose
   spacing is the `size` of its particle group, from its seed point out to the
   faces of its box region. The lattice goes through the seed point moved to a
   multiple of the spacing (so sources of the same particle size line up), and
   a particle is kept when its center is at least a tenth of the spacing
   inside every face. Particles of different sources are not compared, so two
   sources whose boxes overlap make overlapping particles;
2. **computes the number of neighbors and the density** of every particle (see
   "Neighbors and density" below), and, with geometries, stores them in the
   project folder and builds their vertex and triangle lists (see `geometries`);
3. **writes them to disk as the output of time zero**, in the `outputs` folder
   of the project folder: a folder named after the project, next to the
   configuration file. Two HDF5 files are written there:
   `output0.h5` (the particles) and `timeset.h5` (the time of each output: here
   only output 0, at time 0 s). For example, for
   `C:\cases\03_dam_break_3d.json` with `"project_name": "dam_break_3d"`:
   `C:\cases\dam_break_3d\outputs\output0.h5` and
   `C:\cases\dam_break_3d\outputs\timeset.h5`. Older files of the same name
   are replaced;
4. **reads those files back** and shows the particles of output 0 in the 3D
   view, as blue spheres of their size. What you see is what the files hold.

It uses the configuration as it is in the window, saved or not, but the file
must have a name: save a new configuration first. The status bar and the
Session Log say how many particles were created, where they were written and
how many were read back. The particles stay in the view while you edit (they
are not remade: press the button again for that), and are removed when you
open another file or start a new one.

**The output files.** They have the layout of the outputs of the original
ParticlesPlayground, so HDF5 tools (for example HDFView) can open them:

| File | Content |
|---|---|
| `outputs\output<n>.h5` | output number *n*: a group `PARTICLE_DATA` with one entry per particle, in the same order, in `PARTICLE_POSITIONS` (`x`, `y`, `z`, in m), `PARTICLE_SIZES` (m), `PARTICLE_GROUP_IDS` (the position of the particle group in `particle_groups`, from 0) `PARTICLE_VELOCITIES` (`x`, `y`, `z`, in m/s; 0 at the initialization) and `PARTICLE_IS_ACTIVE` (8 bit integers: `1` for a particle in the simulation, `0` for one removed because it left the domain; `1` for every particle at the initialization), `NUMBER_OF_NEIGHBORS` (32 bit integers) and `PARTICLE_CALCULATED_DENSITIES` (kg/m³) |
| `outputs\output<n>.h5`, with geometries | a group `TRIANGLE_DATA` with `TRIANGLES` (`x`, `y`, `z`: the three vertices of each triangle, from 0) and a group `VERTEX_DATA` with `VERTEX_COORDINATES` (`x`, `y`, `z`, in m), the geometries one after the other in the order of `geometries` |
| `outputs\timeset.h5` | the dataset `timeset`: entry *n* is the simulated time, in s, of `output<n>.h5` |

The initialization writes output 0 and a timeset of one entry, `0`. The
simulation then adds an output every `output_interval` seconds, each with its
time in the timeset. If the folder has outputs of an earlier run with higher
numbers, they are not deleted: the timeset lists the outputs of the last run.

**Neighbors and density.** Before each output, output 0 included, two
quantities are computed for every particle:

- **`NUMBER_OF_NEIGHBORS`**: how many other particles are closer than the reach
  of the kernel: 2 *h* with Wendland, 3 *h* with the quintic (*h*: the mean
  smoothing length of the two particles, `kernel_factor` × `size`). A particle
  exactly at that distance is not a neighbor.
- **`PARTICLE_CALCULATED_DENSITIES`** (kg/m³): the SPH density, the mass of the
  particle times the sum of the kernel over itself and its neighbors. The mass
  is the `density` of the material of its particle group times `size`³.

Inside a block of particles the density is close to the one of the material: for
water with a `size` of 0.01 and a `kernel_factor` of 1.3 it is about 1009.5
kg/m³ with Wendland and 999.9 kg/m³ with the quintic. At the surface of the
block there are fewer neighbors, so it is lower (about a quarter at a corner).
Removed particles have 0 neighbors and a density of 0, and they are not counted
as neighbors of the others.

**Running the simulation.** After **Initialize Simulation**, press **Start
Simulation** on the Solver page. The window then:

1. **reads the initial data and the timeset from disk** (`output0.h5` and
   `timeset.h5`): the simulation always starts from the initialization, so you
   can run it again after changing a setting such as the simulation time;
2. in the **GPU** run mode, **copies the particles to the graphics card**;
3. repeats **steps** until the time reaches `simulation_time`. Each step:
   - computes the **timestep** from the particles and the global settings (see
     below), shortened when needed so the time lands exactly on the next
     output time and on the end,
   - **updates the velocity** of every particle with the gravity
     (velocity + gravity × timestep),
   - **updates the position** with that new velocity
     (position + velocity × timestep),
   - **removes the particles that left the domain** (see `domain`): they keep
     the position and velocity they had then and are no longer moved,
   - when the time is a multiple of `output_interval`, computes the neighbors
     and the densities and **writes an output**: `output1.h5`, `output2.h5`,
     ... and the time in `timeset.h5`;
4. **reads the last output back** and shows it in the 3D view.

While it runs, the status bar shows the time reached and the last output
written; the window does not take clicks until the end. The status bar and the
Session Log then say how many steps and outputs there were, the final time and
how long it took. If `simulation_time` is not a multiple of `output_interval`,
the simulation still ends at `simulation_time`, but the last output is the
last multiple before it. For now the particles only fall: there are no forces
between particles nor walls yet (the density is computed but does not move
them), so they fall out of the domain, and are removed there.

**The timestep** is the smallest of three limits of the original
ParticlesPlayground, over every pair of particle groups with at least one
fluid (*h*: the mean smoothing length of the two groups, `kernel_factor` ×
`size`): 0.25 × *h* / *v* (*v*: the largest speed of the particles), 0.125 ×
*h*² / (viscosity / density) and 0.05 × √(*h* / *g*) (*g*: the size of the
gravity). A speed or a gravity of 0 removes its limit. It needs at least one
particle group of a fluid material.

### `particles`

| | |
|---|---|
| **Type** | a group of settings: `visualization_settings` > `opacity`, `color_by`, `color_component` (all visualization) |
| **Required** | no (default: every setting at its default value) |
| **In the window** | project tree > **Particles** (the last item) > Visualization Settings |
| **Example** | `"particles": { "visualization_settings": { "opacity": 1.0, "color_by": "PARTICLE_POSITIONS", "color_component": "y" } }` |

How the particles made by **Initialize Simulation** are drawn in the 3D view.
It changes nothing in the simulation.

| Setting | Kind | Meaning |
|---|---|---|
| `visualization_settings` > `opacity` | visualization | optional, default `1.0`. A number from `0` (invisible) to `1` (opaque): lower it to see through the particles |
| `visualization_settings` > `color_by` | visualization | optional, default `"none"`: every particle in the same blue. Or the name of a quantity saved on disk: `"PARTICLE_POSITIONS"` (m), `"PARTICLE_SIZES"` (m), `"PARTICLE_GROUP_IDS"` (the position of the particle group in `particle_groups`, from 0), `"PARTICLE_VELOCITIES"` (m/s), `"PARTICLE_IS_ACTIVE"` (1 in the simulation, 0 removed), `"NUMBER_OF_NEIGHBORS"` or `"PARTICLE_CALCULATED_DENSITIES"` (kg/m³). Each particle is then colored by its value, from blue (smallest) to red (largest) |
| `visualization_settings` > `color_component` | visualization | optional, default `"magnitude"`. For a quantity that is a vector (`PARTICLE_POSITIONS`, `PARTICLE_VELOCITIES`): `"magnitude"` (its length, √(x² + y² + z²)), `"x"`, `"y"` or `"z"`. Not used by the other quantities (they have one value), nor by `"none"`: the window then writes `"magnitude"` |

Particles has no simulation settings.

**In the window:** click **Particles** in the project tree. In
**Visualization Settings**:

- **Opacity**: type it, or use the arrows (steps of 0.1).
- **Color by**: choose **Solid color**, or a quantity saved on disk. A vector
  quantity has four choices: its **Magnitude** and each component, for example
  `PARTICLE_POSITIONS Magnitude`, `PARTICLE_POSITIONS (x)`,
  `PARTICLE_POSITIONS (y)`, `PARTICLE_POSITIONS (z)`. A quantity with one value
  has one choice, its name (`PARTICLE_SIZES`, `PARTICLE_GROUP_IDS`,
  `PARTICLE_IS_ACTIVE`, `NUMBER_OF_NEIGHBORS`,
  `PARTICLE_CALCULATED_DENSITIES`).

Removed particles (they left the domain) are drawn too, where they left it:
colored by `PARTICLE_IS_ACTIVE`, they are blue (`0`) and the others red (`1`).

The particles in the 3D view change at once. When they are colored by a
quantity, a **color bar** in the bottom left corner of the 3D view shows which
color is which value, from the smallest value of the particles (blue) to the
largest (red); its title is the choice of **Color by**. The colors use the
particles shown, the ones read back from the output: if they do not have the
chosen quantity, they are drawn in the solid color, without a color bar.

![Particles selected, after Initialize Simulation: the particles of the water column](images/ui_particles.png)

![The particles colored by their height, PARTICLE_POSITIONS (y), with the color bar](images/ui_particles_colored.png)

**In the configuration file:**

```json
{
    "project_name": "dam_break_3d",
    "particles": {
        "visualization_settings": {
            "opacity": 1.0,
            "color_by": "PARTICLE_POSITIONS",
            "color_component": "y"
        }
    }
}
```

`particles` can be left out: the default is used. When it is in the file
without its `visualization_settings` (or without one of its settings), the
missing settings are added with their default values (see "Options that must have
visualization settings" in section 3). The window always writes it, as the
last top-level key.

## 5. Common mistakes

In the window, the status bar shows the same messages in red, and the change
is not applied. When you write the file by hand, the solver, the 3D viewer and
the window (File > Open) show them when they read the file.

| Problem | What you see | Fix |
|---|---|---|
| File path is wrong, or the file does not exist | Error: `Could not open configuration file: <path>` | Check the path and the file name. |
| `project_name` is missing | `"project_name" is missing: every configuration file needs one` | Add the `"project_name"` line. |
| Missing or extra comma, missing quote or brace | A json parse error | Compare your file with the minimal example. |
| `project_name` is not text, e.g. `"project_name": 5` | `"project_name" must be text` | Put the value in double quotes. |
| `box_regions` is not a list, e.g. `"box_regions": { ... }` | `"box_regions" must be a list: [ { ... }, { ... } ]` | Put the boxes inside square brackets `[ ... ]`. |
| A box has no `name` | `box_regions[<n>]: the box has no "name"` | Add a `"name"` to the box. `<n>` is the position of the box, starting at 0. |
| Two boxes have the same `name` | `box_regions[<n>]: the name "<name>" is already used by box_regions[<m>]` | Rename one of the two boxes. |
| `box_region` names a box that does not exist (or the case is different, e.g. `"Tank"` for `"tank"`) | `domain: there is no box named "<name>" in box_regions` | Use the exact name of one of the boxes. |
| `domain` is written as a name, e.g. `"domain": "tank"` (the old form) | `domain: must be written as { "box_region": "<box name>" }` | Write `"domain": { "box_region": "tank" }`. |
| `ruler_divisions` is written next to `box_region` instead of inside `visualization_settings` | `domain: "ruler_divisions" only changes the 3D view, so it goes inside "visualization_settings": ...` | Move it: `"visualization_settings": { "ruler_divisions": 10 }`. |
| `visualization_settings` is not written between braces, e.g. `"visualization_settings": 10` | `domain: "visualization_settings" must be written between braces, e.g. { "ruler_divisions": 10 }` | Write `"visualization_settings": { "ruler_divisions": 10 }`. |
| `domain` has no `box_region` | `domain: "box_region" is missing` | Add `"box_region": "<box name>"`. |
| `box_region` is not text, e.g. `"box_region": 3` | `domain: "box_region" must be the name of a box in box_regions (text)` | Write the box name in double quotes. |
| `ruler_divisions` is 0, negative, more than 100, has decimals or is text | `domain: "ruler_divisions" must be a whole number from 1 to 100` | Write a whole number such as `10`, without quotes. |
| A box `name` is empty (`""`) or is not text (e.g. `42`) | `box_regions[<n>]: "name" must not be empty` (or `"name" must be text`) | Give the box a name written in double quotes. |
| A box uses both ways of definition, or neither | `box_regions[<n>]: define the box either with "center" and "dimensions" or with "lower_limit" and "upper_limit"` | Keep only one way. |
| A box has `center` but no `dimensions` (or `lower_limit` without `upper_limit`) | A json error saying the key was not found | Add the missing key. |
| A dimension is zero or negative, or `upper_limit` is not above `lower_limit` | `box_regions[<n>]: Box dimensions must be positive real numbers` (or `Upper bounds must be greater than lower bounds`) | Fix the numbers. |
| A coordinate is missing, e.g. no `"z"` | A json error saying the key was not found | Every 3D value needs `x`, `y` and `z`. |
| `geometries` is not a list | `"geometries" must be a list: [ { ... }, { ... } ]` | Put the geometries inside square brackets `[ ... ]`. |
| A geometry has no `name` or `file`, or one that is not text or is empty | `geometries[<n>]: "file" is missing` (or `"name" must not be empty`, or `"file" must not be empty (the path of an STL file)`) | Give each geometry a name and the path of an STL file. |
| Two geometries have the same `name` | `geometries[<n>]: the name "<name>" is already used by geometries[<m>]` | Rename one of them. |
| `maximum_edge_size` is 0, negative or not a number | `geometries[<n>]: "maximum_edge_size" must be greater than 0 (m)` (or `must be a number`) | Write a number greater than 0, without quotes. |
| A maximum edge size larger than the largest edge of the file (in the window) | `geometry "<name>": the maximum edge size cannot be larger than the largest edge of the file, ...` | Use a smaller value: triangles are never merged. |
| The STL file of a geometry cannot be read | `STL file <path>: could not open it` (or `it is not an STL file ...`, `the file is cut short`, `it has no triangles`), on the geometry page and in the Session Log; **Initialize Simulation** fails | Correct `file`, or export the STL file again. |
| `materials` is not written between braces, or `fluid_materials` / `solid_materials` is not a list | `materials: must be written as { "fluid_materials": [ ... ], "solid_materials": [ ... ] }` (or `"fluid_materials" must be a list`) | Follow the example of `materials` in section 4. |
| A material has no `name`, an empty one, or the name of another material (fluid or solid) | `materials > fluid_materials[<n>]: the material has no "name"` (or `"name" must not be empty`, or `the name "<name>" is already used by solid_materials[<m>]`) | Give each material its own name. |
| A property of a material is missing or is not a number | `materials > fluid_materials[<n>]: "viscosity" is missing` (or `must be a number`) | Add the value, without quotes. |
| A property is 0 or negative | `materials > fluid_materials[<n>]: "viscosity" must be greater than 0 (Pa s)` | Fix the value; the unit is in the message. |
| A solid has `viscosity` | `a solid material has no "viscosity" (a fluid has)` | Remove it, or move the material to the fluid list. |
| `particle_groups` is not a list | `"particle_groups" must be a list: [ { ... }, { ... } ]` | Put the groups inside square brackets `[ ... ]`. |
| A particle group has no `name`, an empty one, or the name of another group | `particle_groups[<n>]: the particle group has no "name"` (or `"name" must not be empty`, or `the name "<name>" is already used by particle_groups[<m>]`) | Give each group its own name. |
| A particle group has no `size` or `kernel_factor`, or one that is not a number or not greater than 0 | `particle_groups[<n>]: "size" is missing` (or `must be a number`, or `must be greater than 0 (m)`) | Fix the value, without quotes. |
| A particle group has no `material`, or names a material that does not exist | `particle_groups[<n>]: "material" is missing` (or `"material": there is no material named "<name>" in materials`) | Use the exact name of one of the materials. |
| Deleting (in the window) a material that a particle group uses | `the material "<name>" is used by the particle group "<group>": ...` | Give the group another material, or delete the group first (or with it). |
| `sources` is not written between braces | `sources: must be written as { "volumetric_sources": [ ... ] }` | Write `"sources": { "volumetric_sources": [ ... ] }`. |
| `volumetric_sources` is not a list | `sources: "volumetric_sources" must be a list: [ { ... }, { ... } ]` | Put the sources inside square brackets `[ ... ]`. |
| A volumetric source has no `name`, or an empty one | `sources > volumetric_sources[<n>]: the source has no "name"` (or `"name" must not be empty`) | Give the source a name in double quotes. |
| Two volumetric sources have the same `name` | `sources > volumetric_sources[<n>]: the name "<name>" is already used by volumetric_sources[<m>]` | Rename one of them. |
| A volumetric source has no `particle_group`, or names a group that does not exist | `sources > volumetric_sources[<n>]: "particle_group" is missing` (or `"particle_group": there is no particle group named "<name>" in particle_groups`) | Use the exact name of one of the particle groups. Files written before particle groups existed need this key. |
| Deleting (in the window) a particle group that a volumetric source uses | `the particle group "<name>" is used by the volumetric source "<source>": ...` | Give the source another particle group, or delete the source first (or with it). |
| A volumetric source has no `box_region`, or names a box that does not exist | `sources > volumetric_sources[<n>]: "box_region" is missing` (or `"box_region": there is no box named "<name>" in box_regions`) | Use the exact name of one of the boxes. |
| `seed_point` is neither `"center"` nor a point | `sources > volumetric_sources[<n>]: "seed_point" must be "center" or a point { "x": 0.0, "y": 0.0, "z": 0.0 }` | Write `"center"` or `{ "x": ..., "y": ..., "z": ... }`. |
| A custom `seed_point` is outside its box region | `sources > volumetric_sources[<n>]: "seed_point" (x, y, z) is outside its box region "<name>" ...` | Move the point inside the box, or use `"center"`. |
| Deleting (in the window) a box region that a source uses | `the box "<name>" is used by the volumetric source "<source>": ...` | Give the source another box region, or delete the source first. |
| `global_settings` is not written between braces | `global_settings: must be written as { "gravity": { ... }, ... }` | Follow the example of `global_settings` in section 4. |
| `gravity` written at the top level (the old place) | `gravity: now goes inside "global_settings": ...` | Move it: `"global_settings": { "gravity": { ... } }`. |
| `gravity` is not written between braces, e.g. `"gravity": [0, -9.81, 0]` | `global_settings > gravity: must be written as { "x": 0.0, "y": -9.81, "z": 0.0 } (m/s2)` | Write the three numbers with their names `x`, `y`, `z`. |
| `gravity` misses a coordinate, or one is not a number | `global_settings > gravity: "y" is missing` (or `"z" must be a number`) | Give all three, without quotes. |
| `maximum_expected_velocity` is 0, negative or not a number | `global_settings: "maximum_expected_velocity" must be greater than 0 (m/s)` (or `must be a number (m/s)`) | Write a number greater than 0, without quotes. |
| `kernel_type` is not one of the kernels, e.g. `"Wendland"` or `"gaussian"` | `global_settings: "kernel_type" must be "wendland" or "quintic"` | Write `"wendland"` or `"quintic"`, in lower case. |
| `solver` is not written between braces | `solver: must be written as { "simulation_time": 1.0, "output_interval": 0.01, "run_mode": "gpu" }` | Follow the example of `solver` in section 4. |
| `simulation_time` or `output_interval` is 0, negative or not a number | `solver: "simulation_time" must be greater than 0 (s)` (or `must be a number (s)`) | Write a number greater than 0, without quotes. |
| `run_mode` is not `"gpu"` nor `"cpu"`, e.g. `"GPU"` | `solver: "run_mode" must be "gpu" or "cpu"` | Write `"gpu"` or `"cpu"`, in lower case. |
| `particles` is not written between braces | `particles: must be written as { "visualization_settings": { "opacity": 1.0 } }` | Follow the example of `particles` in section 4. |
| `opacity` written directly in `particles` | `particles: "opacity" only changes the 3D view, so it goes inside "visualization_settings": ...` | Move it into `"visualization_settings"`. |
| `opacity` is below 0, above 1 or not a number | `particles: "opacity" must be a number from 0 (invisible) to 1 (opaque)` | Write a number from 0 to 1, without quotes. |
| `color_by` is not `"none"` nor a quantity saved on disk, e.g. `"positions"` | `particles: "color_by" must be "none" or a quantity saved on disk: "PARTICLE_POSITIONS", "PARTICLE_SIZES", "PARTICLE_GROUP_IDS", "PARTICLE_VELOCITIES", "PARTICLE_IS_ACTIVE", "NUMBER_OF_NEIGHBORS", "PARTICLE_CALCULATED_DENSITIES"` | Write one of those names exactly, in upper case. |
| `color_component` is not one of the components, e.g. `"X"` | `particles: "color_component" must be "magnitude", "x", "y" or "z"` | Write one of those, in lower case. |
| **Start Simulation** before **Initialize Simulation** | `Start Simulation: simulation: cannot read the initial data (press Initialize Simulation first): ...` | Press **Initialize Simulation**, then **Start Simulation**. |
| **Start Simulation** without a particle group of a fluid material | `... timestep: there is no particle group of a fluid material, so nothing limits the timestep (add one in particle_groups)` | Give at least one particle group a fluid material. |
| **Initialize Simulation** on a configuration that was never saved | `Initialize Simulation: save the configuration file first. The outputs are written next to it.` | Save the configuration (File > Save As), then press the button again. |
| Moving a box region (in the window) away from a custom seed point of its source | `the seed point of the volumetric source "<source>" would be outside the box "<name>": ...` | Move the seed point first, or use the center. |

Tip: paste your file into any online JSON validator, or open it in VS Code,
which underlines JSON mistakes for you.

## 6. Creating a configuration file step by step

**In the window**

1. Start the window (section 3) and choose **File > New**.
2. Click **Project** and type your project name in **Name**.
3. Right-click **Regions** > **Add box region**, and set its name and size.
   Repeat for each box region.
4. Right-click **Materials** > **Add fluid material** or **Add solid
   material** for each material, and set its properties.
5. Right-click **Particle Groups** > **Add particle group** for each group,
   and set its size, kernel factor and material.
6. Right-click **Sources** > **Add volumetric source** for each source, and
   choose its box region and seed point.
7. Click **Domain**, choose the box region where the simulation happens, and
   set the **Ruler divisions** if 10 does not suit you.
8. **File > Save** and choose a file name, for example `my_project.json`.

**By hand**

1. Create a new text file named `my_project.json`.
2. Paste the minimal example from section 2.
3. Replace `my_first_project` with your own project name.
4. Add `box_regions`, `materials`, `particle_groups`, `sources` and `domain`
   if you need them (section 4).
5. Save the file. You can open it in the window to check it in 3D.

## 7. Looking at your configuration file in 3D (without the window)

The **post processor** reads a configuration file and opens a 3D window that
only shows what you described, without editing. Use it to check that your
boxes are where you think they are. Unlike the window, it draws **all** the
`box_regions`:

- the **faces** of each box are transparent, with a different color for each box
  (a box has the same color here and in the window);
- the **edges** are black lines, 3 pixels wide;
- the **domain** box has its ruler, with the x, y and z coordinates (see
  `domain` in section 4);
- the camera starts looking at the scene from an angle, with **all the boxes
  in view**.

Open PowerShell **in the project folder** (the folder that contains `build`,
`docs` and `examples`), for example:

```powershell
cd C:\repos\ParticlesPlayground2
```

The paths below are relative to that folder, so the commands fail with
"module 'build' could not be loaded" if you run them from another folder.
Run the viewer giving the path of your configuration file:

```powershell
.\build\release\src\postprocessor\ppg_postprocessor.exe my_project.json
```

The [examples](../examples/README.md) folder has ready-made configuration files
to try, for example:

```powershell
.\build\release\src\postprocessor\ppg_postprocessor.exe examples\03_dam_break_3d.json
```

(Build it first with `scripts\setup.ps1`, see the Developer Guide.)

**Controls** (the same in the 3D view of the ParticlesPlayground2 window)

| Action | What it does |
|---|---|
| Left mouse button, drag | rotate the view |
| Middle mouse button, drag (or Shift + left button) | move the view sideways |
| Right mouse button, drag (or mouse wheel) | zoom in and out |
| `r` | reset the camera to see everything again |
| `q` or `e` | close the window (post processor only) |

The vertical direction of the window is the **y axis**. If the file has no
`box_regions`, the program prints a warning and shows an empty window. If the
file has a mistake, it prints the error message (see section 5) and closes.

**Saving a picture.** Add `--screenshot` and a file name to save the view as a
PNG image instead of opening a window:

```powershell
.\build\release\src\postprocessor\ppg_postprocessor.exe my_project.json --screenshot view.png
```

---

*Developers: see the [Developer Guide](developer_guide.md) for how the solver
reads this file and how the window is built.*
