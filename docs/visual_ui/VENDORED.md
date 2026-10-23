# Merged visual_ui snapshot

This is the snapshot of the `Visual_UI` project that is merged into OwlMonitor.
There is no separate `third_party/visual_ui` tree and no sibling `../Visual_UI`
checkout; visual_ui's sources live in the same `src/` as the app.

- **Source**: local `Visual_UI/` working tree at the time of merging.
- **Merged on**: 2026-10-23
- **Source files**: copied into `Owl_Monitor/src/`. Two files were renamed to
  avoid colliding with app files:
  - `main.cpp` → `visual_ui_example.cpp` (the upstream example, not built)
  - `renderer.cpp` → `vu_renderer.cpp` (visual_ui's own renderer; the app's
    front end stays `renderer.cpp`)
- **Build support**: `cmake/ExtractShaders.cmake` and `cmake/EmbedSpirv.cmake`
  moved to `Owl_Monitor/cmake/`; GLFW 3.4 moved to `Owl_Monitor/deps/glfw/`;
  `stb_truetype.h` is the existing copy in `Owl_Monitor/deps/`.
- **Tests / docs**: visual_ui's tests moved to `tests/visual_ui/` (built only
  with `-DOWL_BUILD_VISUAL_UI_TESTS=ON`); its docs and README moved to this
  `docs/visual_ui/` directory.
- **Dropped from the snapshot**: `CMakeLists.txt`, `CMakePresets.json`,
  `cmake/visual_uiConfig.cmake.in`, `.clang-format` and `.gitignore`; OwlMonitor's
  own CMake defines the `visual_ui` static library directly. Build artifacts
  (`build-macos/`, `target/`), `.vscode/`, `.DS_Store` and analyzer output were
  never copied.
- **GLFW**: OwlMonitor builds `deps/glfw` instead of fetching it from the
  network, so a configure/build needs only the Vulkan toolchain (MoltenVK,
  Vulkan headers, `glslc`).
- **License**: the upstream `Visual_UI` tree does not contain a license file.
  Treat this snapshot as all rights reserved unless the upstream project adds a
  license; clarify the licensing before distributing binaries.

When updating visual_ui, replace its files in `src/`, `tests/visual_ui/` and
`docs/visual_ui/`; keep the two renames above and OwlMonitor's CMake target
definition.
