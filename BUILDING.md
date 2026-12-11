# Shared C/C++ build commands

GNU Make is the command entry point. CMake uses CXX as the language name for C++.

| Command | Behavior |
| --- | --- |
| `make` / `make build` | Stop this checkout's application, configure, build Release |
| `make run ARGS="..."` | Build and launch with arguments |
| `make stop` / `make kill` | Stop this checkout's executable |
| `make clean` | Stop and remove a verified build directory inside the checkout |
| `make rebuild` | Clean and build without launching |
| `make debug` / `make release` | Build the selected configuration |
| `make test` | Run existing tests; fail clearly if none exist |
| `make install` | Build and register a command for this checkout |
| `make uninstall` | Remove managed command launchers |
| `make help` | Show commands and project extensions |

Overrides: CONFIG (Release), BUILD_DIR (build), GENERATOR (Ninja), ARGS, CMAKE, CTEST, CMAKE_ARGS, BUILD_ARGS. PencilBridge is Windows-only. Visual Studio and Ninja Multi-Config use the selected configuration's executable path. If a cache uses another generator, select that generator or use a new BUILD_DIR; do not delete an unrelated build directory.

Windows installation creates a managed command in %LOCALAPPDATA%/CxxTools/bin and adds that one directory to user PATH. It points to the executable in this checkout so runtime DLLs, modules and assets stay together. Open a new terminal after installing. Reinstall after moving the checkout. Uninstall preserves shared PATH entries used by other tools.

Use the root Makefile and scripts as the standard for new C/C++ projects. Repository AGENTS.md preserves this command format for future work. The launch path requires no certificate provisioning.

Validation: run `make test` to build and run the focused input parser checks. No automated GUI or iPad tests are configured.

Native acceptance:
0. Windows host UI: resize to minimum and maximize; move between monitors at 100/150/200% DPI. Check keyboard Tab/Shift+Tab, Copy address, target selection without stealing focus, explicit Focus target, connection indicator, mapping dimensions, enabled/disabled controls and scrollable Activity log.
1. Fresh checkout: `make run`, then `make install` and launch `pencilbridge`; the window and HTTP server must appear.
2. Connect Safari, draw with pressure/tilt, test hover on capable hardware, finger/mouse/gesture input and target aspect ratio.
3. Close or minimize the target mid-stroke, switch targets/whiteboard, background Safari, disconnect/reconnect, and verify no stuck input.
4. Draw a long whiteboard session, change brush color, resize/clear/clip; ensure the UI remains responsive.
5. Send clipboard images both directions, including repeated transfers during drawing; verify no freeze and correct colors.
6. Reconnect repeatedly and shut down with an active browser; verify bounded process threads and prompt exit.
7. Validate HTTP keep-awake fallback on iPad; use Auto-Lock settings if unsupported.

GHCM changes were source-reviewed; native Windows builds and iPad acceptance remain pending.
