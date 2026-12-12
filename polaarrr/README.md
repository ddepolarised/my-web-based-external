## the already built exe for version `2c6fd5e09aaf4cfa` is in polaaarrr\x64\Release\GetPolarV1.exe



## Compatibility

- Windows 10 or Windows 11, x64
- Visual Studio with C++20 and the MSVC v143 toolset
- Windows 10 SDK
- Direct3D 11
- Target client version: `2c6fd5e09aaf4cfa`

The target client and its memory layout may change after an update. The
memory offsets are version-specific and are not guaranteed to remain valid.

## Source overview

| Path | Purpose |
| --- | --- |
| `source/entry_point.cpp` | Application entry point and worker-thread lifecycle |
| `source/memory/` | Process discovery and process-memory operations |
| `source/engine/` | Data model, instance, camera, and engine structures |
| `source/modules/tracking/` | Target-selection and tracking implementations |
| `source/modules/visuals/` | Overlay and entity-visualization implementations |
| `source/graphics/overlay/` | Direct3D 11 and Win32 overlay setup |
| `source/graphics/interface/` | ImGui configuration and controls |
| `source/utilities/` | Cache, console, task, settings, and web helpers |
| `source/vendors/` | Vendored ImGui and graphics-support libraries |
| `tests/` | Synthetic and live-target test utilities |

## Building

1. Open `polar.slnx` in Visual Studio.
2. Select `Release` and `x64`.
3. Build the solution.

The project uses C++20 and CMake-style source includes; the Visual Studio
project already provides the required source and vendor include paths.
The release build links D3D11 and the static libraries bundled in
`source/vendors`.

Expected executable:

```text
x64\Release\polar.exe
```

The exact output location can vary if Visual Studio project settings or
configuration properties have been changed.

## Using the source privately

For normal development, use the synthetic test suite rather than a live
third-party process:

```bat
cd tests
run_tests.bat
```

The test runner builds the suite into `tests\bin` and runs the automated
checks. It includes tests for memory-layout simulation, instance traversal,
entity caching, math/projection behavior, and the raycast module's safe
inactive state.

Before running live-target experiments, review the implementation and offsets
in an authorized, isolated environment. Keep those experiments private and
never use them against accounts or systems you do not own or have explicit
permission to test.

## Test utilities

| Test | Purpose |
| --- | --- |
| `fake_target.cpp` | Creates a synthetic process with representative memory layouts |
| `selftest.cpp` | Checks memory attachment, traversal, cache, and layout handling |
| `mathtest.cpp` | Checks CFrame and projection math |
| `raycasttest.cpp` | Checks raycast-module state and inactive behavior |
| `probe.cpp` | Diagnostic tool for a live process; useful only for offset validation |

The live probe is not required for the automated suite. It should be run only
as an authorized compatibility diagnostic.

## Configuration and shutdown

Runtime settings are restored and saved by the web/settings utility. The
application starts a console and background worker threads, initializes the
engine and overlay, and closes when Enter is pressed or stdin is closed.

On exit, the application requests cleanup of runtime state. Treat all settings
and generated cache files as local private state and do not copy them into a
public repository.

## Updating offsets

When compatibility breaks:

1. Rebuild the source in an authorized environment.
2. Run the synthetic tests first.
3. Compare diagnostic probe output against `source/engine/offsets/offsets.hpp`.
4. Update only the affected version-specific structures.
5. Re-run both synthetic tests and authorized compatibility checks.

Do not assume that an offset update alone makes a new client version supported.
Memory layouts, process protections, and application behavior can change in
ways that require source-level changes.

## Credit

Credit: **@depolarised on Discord**.
