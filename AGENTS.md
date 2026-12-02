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
  - A new json key must be added to `ParticlesPlaygroundSolver::option_keys()` and written in code format (e.g. `` `center` ``) in `docs/user_manual.md`, or `test_docs_cover_options` fails.
- **Follow the C++ Core Guidelines**, enforced by `.clang-tidy`, `.clang-format` and MSVC `/W4 /WX`. Details are in the developer guide ("Code quality"). The essentials: everything `const` that can be; data members `private` with `const` getters; initialize at declaration; no raw `new`/`delete`; no C-style casts; `[[nodiscard]]` on getters; braces on every `if`/`for`/`while`; on error leave objects unchanged. Fix the cause of a lint finding, don't silence it; `// NOLINT(check)` needs a short reason.
- **Examples:** when a new option is added, add or extend a file in `examples/` that uses it (`test_examples_are_valid` loads them all).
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
