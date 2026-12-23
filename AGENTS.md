# AGENTS.md (pyTorch-Studio)

## Scope / sources of truth
- No existing agent instruction files (`AGENTS.md`/`CLAUDE.md`/Cursor/Copilot) were present.
- No README, CI workflows, or test harness were found. Trust `CMakeLists.txt` and `src/` over assumptions.
- Repo is a Qt6/C++17 desktop IDE app (CMake project `pytorch-studio`), not a Python package. Root `requirements.txt` is a pinned Python env list, not the app build manifest.

## Build / run
- Configure + build (CMake):
  - `cmake -S . -B build/local-debug -DCMAKE_BUILD_TYPE=Debug`
  - `cmake --build build/local-debug -j`
- Run built binary: `./build/local-debug/pytorch-studio`
- Existing local build dirs may already exist under `build/` (e.g. `build/Qt_6_11_1_qt6-Debug` uses system Qt at `/usr/lib/cmake/Qt6`); prefer creating/using an explicit build dir instead of editing generated `build/*` contents.
- No `enable_testing`/`add_test` targets and no `tests/` dir; Qt6::Test is linked but there is no configured test command.

## Code layout (real entrypoints)
- Single executable target from `CMakeLists.txt`; almost all app code lives in `src/`.
- `src/main.cpp`: app bootstrap (Qt/KDE env vars, font/palette, splash, log file, message handler, then `Neuro_programm`).
- `src/neuro_programm.{h,cpp}`: main window / central IDE orchestration (large).
- Key subsystems (see matching `src/*.h/.cpp`): project/session (`projectmanager`, `start_progect`, `documentmanager`, `configmanager`), Python env/Jupyter/TensorBoard/HF (`pythonenvmanager`, `jupytermanager`, `jupyterclient`, `tensorboardmanager`, `huggingfacemanager`), editor/LSP/UI panels (`codeeditor`, `ai_panel`, `debug_panel`, `panel_other`), STM/USB/debug (`prog_stm*`, `usbreceiver`, `debugmanager`).
- `projects/`, `models/`, `Logs/`, `venv/`, `build/` are runtime/gitignored dirs (see `.gitignore`); do not treat them as source.
- `scripts/` contains runtime helper Python scripts (`server.py`, `ui_renderer.py`, `thermal_parser.py`, `nn_inference.py`, `Modelfile`), not build/install entrypoints.

## Non-obvious constraints / gotchas
- CMake links `${TORCH_LIBRARIES}` but does not `find_package(Torch)`; if torch linkage fails/config changes, fix CMake explicitly rather than guessing.
- `main.cpp` is Linux-specific: forces KDE platform theme, sets fontconfig paths, disables QtWebEngine sandbox, and passes Chromium flags `--disable-web-security --allow-file-access-from-files` for local xterm.js loading.
- Startup side effects: it does **not** preload any Ollama model at startup (models stay out of memory by default). Loading/unloading is controlled from the toolbar dropdown `btnAiMemoryToggle` (right of the minimap toggle): clicking a model loads it (only one at a time), "Выгрузить из памяти" unloads it; each operation's outcome is reported via `sendSystemNotification` (D-Bus) and `qInfo`. AI chat/generation entry points (`sendChatMessageToAI`, `onPromptSubmitted`, `aiCodeGenerationRequested`, `LocalAiManager::sendChatCommand`/`requestChatGeneration`) first check `/api/ps` via `LocalAiManager::isModelLoaded()` and refuse to send (showing a diagnostic message) if the required model is not loaded — so a chat request never silently loads a model. On app close, `LocalAiManager::stopServer()` queries `/api/ps` and unloads only models actually present, without D-Bus notifications. It also creates `Logs/` under the detected project root and installs a global Qt message handler that writes timestamped logs to `Logs/application_log_*.txt`.
- Project-root detection in `main.cpp` walks up from `__FILE__` looking for `pyTorch-Studio.pro`, `CMakeLists.txt`, or a `pyTorch-Studio` dir name; keep this in mind when running from unusual working dirs/build layouts.
- Config storage is inconsistent across code (verify before changing): `ConfigManager` uses `QSettings(IniFormat, UserScope, "PyTorchStudio","pytorch-studio")`; `ProjectManager`/much of `Neuro_programm` use hardcoded `~/.config/PyTorchStudio/pystudio.conf` and `~/.config/PyTorchStudio/IDE.conf`; some code uses `QSettings("PyTorchStudio","IDE"/"EditorSettings"/"pytorch-studio")`.
- `PythonEnvManager` currently hard-prioritizes `/home/elf/venv/bin/python` (then `/home/elf/pyTorch-Studio/venv/bin/python`, then system python) and treats torch presence as a site-packages directory check; changes here affect project environment detection.
- UI/resource files (`*.ui`, `src/resources.qrc`) are compiled via Qt AUTOUIC/AUTORCC; add new Qt sources/resources to `CMakeLists.txt` (`PROJECT_SOURCES` / target sources) or they will not build.
