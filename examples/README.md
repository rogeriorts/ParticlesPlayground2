# Examples

Example configuration files. Open any of them in the 3D viewer. First build the
project with `scripts\setup.ps1`, then open PowerShell **in the project
folder** (the paths below are relative to it):

```powershell
cd C:\repos\ParticlesPlayground2
.\build\release\src\postprocessor\ppg_postprocessor.exe examples\03_dam_break_3d.json
```

| File | What it shows |
|---|---|
| `01_minimal.json` | the smallest valid file: only `project_name`. The viewer shows an empty window and a warning |
| `02_three_boxes.json` | three boxes of different sizes, far from each other |
| `03_dam_break_3d.json` | a tank, a water column and an obstacle, like a dam break setup (`y` is up). The tank is the `domain` |
| `04_both_ways_to_define_a_box.json` | boxes given by center and dimensions, and by lower and upper limits, including overlapping boxes |
| `05_open_box.json` | a geometry read from an STL file (`open_box.stl`, the open box of the original ParticlesPlayground) inside the domain, its triangles subdivided to a maximum edge size of 0.1 m |
| `06_water_in_open_box.json` | about 230 000 water particles inside the open box, colored by density (the box does not stop them yet) |

Save a picture instead of opening a window:

```powershell
.\build\release\src\postprocessor\ppg_postprocessor.exe examples\02_three_boxes.json --screenshot three_boxes.png
```

To edit an example in the window, open a copy so the example stays as it is:

```powershell
New-Item -ItemType Directory -Force tmp | Out-Null
Copy-Item examples\03_dam_break_3d.json tmp\
# (for 05_open_box.json, copy open_box.stl with it)
.\build\release\src\gui\ppg_gui.exe tmp\03_dam_break_3d.json
```

How to write your own file: see the [User Manual](../docs/user_manual.md).
These files are starting points, free to change. A test
(`test_examples_are_valid`) only checks that every `.json` file in this folder
loads. Tests never use them as test data (theirs are in `tests/<test name>/`).
