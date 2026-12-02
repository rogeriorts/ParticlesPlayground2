# ParticlesPlayground2 — User Manual

This manual explains how to set up a simulation. A simulation is described by a
single **configuration file**: a JSON file that you write. As the solver grows,
new options will be added here.

> **Status:** the solver currently reads three options: `project_name`,
> `box_regions` and `domain`. The list of options below is complete for the
> current version.

---

## 1. What is a configuration file?

The configuration file is a plain text file, written in
[JSON](https://www.json.org), that holds all the settings of one simulation.
You can create it with any text editor (Notepad, VS Code, ...). Save it with
the extension `.json`, for example `my_project.json`.

JSON has a few simple rules:

- The whole file is wrapped in curly braces `{ ... }`.
- Each option is a pair `"key": value`.
- Text values go inside double quotes: `"like this"`.
- Pairs are separated by commas. There is **no comma after the last pair**.
- Keys are case sensitive: `project_name` is not `Project_Name`.

## 2. Minimal example

```json
{
    "project_name": "my_first_project"
}
```

This is a complete and valid configuration file.

## 3. Options

### `project_name`

| | |
|---|---|
| **Type** | text (string) |
| **Required** | yes |
| **Example** | `"project_name": "dam_break"` |

The name of your project. It is read when the solver loads the file and is
stored in the solver as `project_name`.

Tips for choosing a name:

- Use letters, numbers, `_` and `-`. Avoid spaces and accents, because the
  name may later be used to name folders and files.
- Pick something that tells you what the simulation is, such as
  `dam_break_2D` or `rolling_tire_test`.

### `box_regions`

| | |
|---|---|
| **Type** | list of boxes |
| **Required** | no (default: no boxes) |

A list of box-shaped regions. Boxes are axis-aligned (their faces are parallel
to the x, y and z axes). Each box is written between braces, and the boxes are
separated by commas inside square brackets `[ ... ]`.

A point or size in 3D (such as `center`) is written as an object with the
three coordinates:

```json
{ "x": 0.0, "y": 0.0, "z": 0.0 }
```

Every box has a `name` and is defined in **one of two ways** (choose one,
never both).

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

| Key | Meaning |
|---|---|
| `lower_limit` | the corner with the smallest x, y and z |
| `upper_limit` | the opposite corner with the largest x, y and z. Each coordinate must be greater than the one in `lower_limit` |

Whichever way you use, the solver works out the other values for you. The two
boxes below are the same box:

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

### `domain`

| | |
|---|---|
| **Type** | text: the `name` of one of the boxes in `box_regions` |
| **Required** | no (default: no domain) |
| **Example** | `"domain": "tank"` |

The domain is the region of space where the simulation happens. You define it
in two steps: first describe the box in `box_regions`, then give its name to
`domain`. The box stays in `box_regions` too, so the post processor still
draws it.

```json
{
    "project_name": "dam_break_3d",
    "domain": "tank",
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
    ]
}
```

The domain can be any of the boxes, and `domain` can be written before or after
`box_regions` in the file. The name must match exactly, including upper and
lower case letters.

## 4. Common mistakes

| Problem | What you see | Fix |
|---|---|---|
| File path is wrong, or the file does not exist | Error: `Could not open configuration file: <path>` | Check the path and the file name. |
| `project_name` is missing | A json error saying the key was not found | Add the `"project_name"` line. |
| Missing or extra comma, missing quote or brace | A json parse error | Compare your file with the minimal example. |
| `project_name` is not text, e.g. `"project_name": 5` | A json type error | Put the value in double quotes. |
| A box has no `name` | `box_regions[<n>]: the box has no "name"` | Add a `"name"` to the box. `<n>` is the position of the box, starting at 0. |
| Two boxes have the same `name` | `box_regions[<n>]: the name "<name>" is already used by box_regions[<m>]` | Rename one of the two boxes. |
| `domain` names a box that does not exist (or the case is different, e.g. `"Tank"` for `"tank"`) | `domain: there is no box named "<name>" in box_regions` | Use the exact name of one of the boxes. |
| `domain` is not text, e.g. `"domain": 3` | `domain: must be the name of a box in box_regions (text)` | Write the box name in double quotes. |
| A box `name` is empty (`""`) or is not text (e.g. `42`) | `box_regions[<n>]: "name" must not be empty` (or `"name" must be text`) | Give the box a name written in double quotes. |
| A box uses both ways of definition, or neither | `box_regions[<n>]: define the box either with "center" and "dimensions" or with "lower_limit" and "upper_limit"` | Keep only one way. |
| A box has `center` but no `dimensions` (or `lower_limit` without `upper_limit`) | A json error saying the key was not found | Add the missing key. |
| A dimension is zero or negative, or `upper_limit` is not above `lower_limit` | `box_regions[<n>]: Box dimensions must be positive real numbers` (or `Upper bounds must be greater than lower bounds`) | Fix the numbers. |
| A coordinate is missing, e.g. no `"z"` | A json error saying the key was not found | Every 3D value needs `x`, `y` and `z`. |

Tip: paste your file into any online JSON validator, or open it in VS Code,
which underlines JSON mistakes for you.

## 5. Creating a configuration file step by step

1. Create a new text file named `my_project.json`.
2. Paste the minimal example from section 2.
3. Replace `my_first_project` with your own project name.
4. Save the file.
5. Give the path of this file to the solver.

## 6. Looking at your configuration file in 3D

The **post processor** reads a configuration file and opens a 3D window that
shows what you described. Use it to check that your boxes are where you think
they are. For now it draws the `box_regions`:

- the **faces** of each box are transparent, with a different color for each box;
- the **edges** are black lines, 3 pixels wide;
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

**Controls**

| Action | What it does |
|---|---|
| Left mouse button, drag | rotate the view |
| Middle mouse button, drag (or Shift + left button) | move the view sideways |
| Right mouse button, drag (or mouse wheel) | zoom in and out |
| `r` | reset the camera to see everything again |
| `q` or `e` | close the window |

The vertical direction of the window is the **y axis**. If the file has no
`box_regions`, the program prints a warning and shows an empty window. If the
file has a mistake, it prints the error message (see section 4) and closes.

**Saving a picture.** Add `--screenshot` and a file name to save the view as a
PNG image instead of opening a window:

```powershell
.\build\release\src\postprocessor\ppg_postprocessor.exe my_project.json --screenshot view.png
```

---

*Developers: see the [Developer Guide](developer_guide.md) for how the solver
reads this file.*
