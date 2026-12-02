# ParticlesPlayground2 — instructions for AI assistants

SPH solver in C++17 and CUDA (Windows, MSVC, vcpkg, CMake). The owner gives
the directions; the assistant writes the code.

## Before you start
- Read `docs/developer_guide.md`: environment, solver workflow, test rules.
- Read `docs/user_manual.md` if the task touches the configuration file (the json file written by the user).
- Old reference project (read-only, source of ideas): `C:\repos\ParticlesPlayground`.

## Rules
- **No feature without a test.** Write it together with the feature (Catch2 v3, in `tests/`, registered in `tests/CMakeLists.txt`). Follow the test guidelines in the developer guide.
- **Keep the docs in sync.** When an option or behavior changes, update `docs/user_manual.md` and `docs/developer_guide.md` in the same change. This is enforced:
  - `scripts/check_docs.ps1` fails if `src/` changed and `docs/` did not (Claude Code Stop hook in `.claude/settings.json`, and the git pre-commit hook in `.githooks/`). Use `PPG_SKIP_DOCS_CHECK=1` only for changes that need no docs, and say why.
  - A new json key must be added to `ParticlesPlaygroundConfiguration::option_keys()` and written in code format (e.g. `` `center` ``) in `docs/user_manual.md`, or `test_docs_cover_options` fails.
- **Follow the C++ Core Guidelines**, enforced by `.clang-tidy`, `.clang-format` and MSVC `/W4 /WX`. Details are in the developer guide ("Code quality"). The essentials: everything `const` that can be; data members `private` with `const` getters; initialize at declaration; no raw `new`/`delete`; no C-style casts; `[[nodiscard]]` on getters; braces on every `if`/`for`/`while`; on error leave objects unchanged. Fix the cause of a lint finding, don't silence it; `// NOLINT(check)` needs a short reason.
- **Examples:** `examples/` holds only starting points for developers and users. When a new option is added, add or extend a file there that uses it (`test_examples_are_valid` checks they all load, nothing more).
- **Test data:** files a test reads live in `tests/<test name>/` (`PPG_TEST_DATA_DIR`), never in `examples/`. Files a test writes go to the system temp folder.
- **Trying the window:** copy the configuration file to `tmp/` (ignored by git) and open the copy, so `examples/` and `tests/` are never saved over.
- **The window follows the project tree standard** (developer guide, "The user interface"): each top-level key of the configuration file is a top-level item of the project tree; what is inside it becomes children in the tree (lists, such as box regions) or settings in the Settings Editor (values). A new option must be shown this way.
- **Simulation settings vs visualization settings:** a setting that only changes the 3D view is a visualization setting: in the json it goes in a `"visualization_settings"` object inside its option, and in the window in the bottom group **Visualization Settings** of the Settings Editor. Settings that affect the simulation stay directly in the option and in the top group **Simulation Settings**. Every visualization setting has a default in `visualization_defaults()` (`particles_playground_configuration.cpp`); the options listed there MUST have visualization settings, and reading a configuration file completes the missing ones with their defaults (validation step). Details in the developer guide.
- **Session log:** every key read from a configuration file is reported in the `ConfigurationReadReport` (found, absent, added, error), which the window prints in its Session Log. A new key must be reported too.
- **The user manual shows both ways** to set every option: in the window (with a screenshot) and in the configuration file (json). After changing the window, run `scripts\take_manual_screenshots.ps1` so the pictures in `docs/images/` match it. The window draws itself into the pictures (`ppg_gui.exe --manual-screenshots`); never make them with simulated clicks or screen captures, which can hit or capture other windows.
- **Terminology:** the json file the user writes is the **configuration file** (never "options file" or "project file"), in code, comments, error messages and docs.
- **Reuse the original definitions** (e.g. `Real`, `Real3`, `PlaygroundSmartBoxDefinition`) from the old project when asked; port only what is needed.
- **Dependencies:** declare in `vcpkg.json`, find in `CMakeLists.txt`. Never install things by hand.
- **Json is only used in `.cpp` files**, never in headers.
- Small, focused changes. Do not commit unless asked.

## Commands (from a terminal with the MSVC environment)
- Full setup, build and test: `powershell -ExecutionPolicy Bypass -File scripts\setup.ps1`
- `cmake --preset release` / `cmake --build --preset release` / `ctest --preset release`

- Lint: `scripts\lint.ps1` (check) and `scripts\lint.ps1 -Fix` (apply fixes and formatting). It needs `cmake --preset release` to have run once.

## Done means
The project builds without warnings, all tests pass, `scripts\lint.ps1` passes, and the docs match the code.
