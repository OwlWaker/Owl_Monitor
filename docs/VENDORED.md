# Vendored vk_window_lib

OwlMonitor's windowing, input and 2D drawing come from **vk_window_lib**, distributed with
this repository so configuring and building never touch the network.

- Upstream: <https://github.com/OwlWaker/vk_window_lib>
- Version: `1.0.0` (first public release, zlib license)
- Snapshot commit: `b356cab98e86703ca9f065a320761f6e23b01b5e` (`Initial commit`, 2026-11-29)
- Location: `deps/vk_window_lib/`

## What is included

The snapshot is the upstream tree except `.git/`, `.github/`, `.vscode/` and build output:

| Path | Purpose |
| --- | --- |
| `CMakeLists.txt`, `cmake/` | library build, shader embedding, MoltenVK discovery and install rules |
| `include/vk_window_lib/` | public headers used by the app |
| `src/` | library implementation (AppKit/GLFW platform, Vulkan/MoltenVK backend, CoreText text) |
| `deps/glfw/` | the trimmed GLFW Cocoa sources the library needs; nothing is downloaded |
| `examples/`, `tests/`, `docs/` | upstream reference material; neither target is built here |
| `LICENSE`, `README.md`, `CHANGELOG.md` | upstream license and documentation |

The app does **not** modify the vendored sources. Root `CMakeLists.txt` only sets the upstream
options (`VK_WINDOW_LIB_BUILD_TESTS`, `VK_WINDOW_LIB_BUILD_DESKTOP_DEMO` and
`VK_WINDOW_LIB_WERROR` off) and adds the directory with `add_subdirectory`.

## Updating

1. Replace `deps/vk_window_lib/` with the new upstream tree, keeping its `deps/glfw/`.
2. Keep this file's version/commit fields in sync.
3. Rebuild and run `ctest --test-dir build/macos --output-on-failure`.
4. For rendering changes, also run the opt-in GPU test:
   `cmake -S . -B build/gpu-tests -DOWL_BUILD_GPU_TESTS=ON && cmake --build build/gpu-tests && ctest --test-dir build/gpu-tests --output-on-failure`.

The upstream API and compatibility policy are documented in `deps/vk_window_lib/docs/API.md`
and `deps/vk_window_lib/docs/COMPATIBILITY.md`.
