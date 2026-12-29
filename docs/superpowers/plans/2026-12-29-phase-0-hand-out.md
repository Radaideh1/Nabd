# Phase 0: Hand It Out Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A student without developer tools downloads one file for Windows or Linux, unpacks it, and the examples run; a crash costs at most half a minute of work.

**Architecture:** The program gets an option `--check` that opens three examples and compares their results; everything that packs or publishes uses it as
proof. CMake's install rules and CPack make one archive for each system with Qt and the C++ runtime in it. A small class `Recovery` keeps copies of unsaved work
and knows nothing about the window.

**Tech Stack:** C++20, Qt 6.8.3 Widgets, CMake with CPack, Catch2, GitHub Actions. No new dependency.

**Spec:** [docs/roadmap.md](../../roadmap.md), phase 0, and [CLAUDE.md](../../../CLAUDE.md).

## Global Constraints

- "Runs on **Windows and Linux**"; CI: "build and test on Windows (MSVC) and Linux (GCC)"; warnings are errors there.
- `core`, `analog`, `mcu`, `devices` and `io` have no Qt. All of this phase is in `app`, CMake and CI.
- "Use original icons, symbols artwork and UI."
- "Do not add dependencies without saying why." Building with Qt 6.4 of Ubuntu must still work; only packing needs Qt 6.8.
- License GPL-3.0-or-later. The archive contains `LICENSE` and the notices for Qt (LGPL-3.0) and nlohmann/json (MIT).
- **Gates.** Task 4 needs the owner's choice of the name. Tasks 5 and 6 need a separate yes each, because they publish. Tasks 1 to 3 need neither.

## What was tried before writing this

On 2026-12-29 a small Qt program outside of the repository was packed with exactly the calls of task 2. Result: an archive of 10 MB with
Qt, the platform plugin and the C++ runtime beside the program, and it started from there with only `C:\Windows\System32` in the path. This computer has the C++ runtime installed too, so that
does not prove a clean computer; therefore task 2 checks for the files by name. Linux could not be tried: there is no Linux on this computer. Qt's script supports
it (`qt6_generate_deploy_app_script`, branch for UNIX).

## Review Focus

1. A computer without Visual C++ and without Qt: the program starts. *(Task 2, files by name)*
2. A folder with Arabic letters and a space, such as `مختبر 1`: the program starts there, and its examples run. *(Task 2)*
3. Two windows are open, one crashes: only the work of that one is offered. *(Task 3)*
4. A copy is damaged or half written: a message, and the program goes on. *(Task 3)*
5. A board in the copy points to its `.ino` with a relative path: the opened copy still finds it. *(Task 3)*

---

### Task 1: The program checks itself

**Files:**
- Create: `app/src/self_check.h`, `app/src/self_check.cpp`
- Modify: `app/src/main.cpp`, `app/CMakeLists.txt`
- Test: `tests/polish_test.cpp`

**Interfaces:**
- Consumes: `examples()`, `MainWindow::openExample(const Example &)`, `Simulation::advance(double)`, `toggle(ItemId)`, `pinValue(ItemId, pin)`, `reading(ItemId)`, `program(ItemId)`
- Produces: `QString app::selfCheck(MainWindow &window)`: empty if all is well, else one English sentence with the name of the example. Option `--check`: exit code 0 or 1, the sentence on stderr.

- [ ] **Step 1: Write the failing test**

```cpp
TEST_CASE("the program checks itself", "[polish]") {
  app::MainWindow window;
  CHECK(app::selfCheck(window).toStdString() == "");
}
```

- [ ] **Step 2: Build `app_tests` and see it fail** because `self_check.h` is missing.

- [ ] **Step 3: Implement `selfCheck`.** It stops the timer of the simulation and moves time with `advance(0.02)`:
  - "Half adder": switches A and B on. `Sum` is `0`, `Carry` is `1`.
  - "Voltage divider": the voltmeter shows 6 V, within 0.01 V.
  - "Blink": within 1.2 s `program(board)->light` is above 0.9 in one frame and below 0.1 in another.

- [ ] **Step 4: Call it in `main()`** if the arguments contain `--check`, before `window.show()`. The window is not shown, no settings are written.

- [ ] **Step 5: Run** `ctest --test-dir build/local -C Release -R app_polish`. Expected: PASS. Then change 6 V to 5 V by hand, see `CircuitLab.exe --check` end with 1, and change it back.

- [ ] **Step 6: Commit** "Let the program check itself"

### Task 2: One archive for each system

**Files:**
- Create: `cmake/Package.cmake`, `tests/check_package.cmake`, `docs/third-party.txt`
- Modify: `CMakeLists.txt` (`include(cmake/Package.cmake)` after `app`)

**Interfaces:**
- Consumes: `--check` of task 1
- Produces: `cpack -C Release` in the build folder makes `<name>-<version>-windows-x64.zip` or `<name>-<version>-linux-x64.tar.gz`; `cmake -DARCHIVE=<file> -P tests/check_package.cmake` ends with 0 if it is good

- [ ] **Step 1: Write `tests/check_package.cmake`.** It unpacks the archive into a new folder `مختبر 1` in the folder for temporary files, and fails with a message unless:
  - `LICENSE` and `third-party.txt` are there;
  - on Windows `bin` has `msvcp140.dll`, `vcruntime140.dll`, `vcruntime140_1.dll`, `Qt6Core.dll`, and `plugins/platforms` has `qwindows.dll`;
  - on Linux `lib` has `libQt6Core.so.6` and `libxcb-cursor.so.0`, and `plugins/platforms` has `libqxcb.so`;
  - the program with `--check` ends with 0 within 60 s, with a `PATH` of only `C:\Windows\System32`, or `/usr/bin:/bin` and no `LD_LIBRARY_PATH`.

- [ ] **Step 2: Run it on a zip of `build/local/app/Release`.** Expected: FAIL, `LICENSE` is missing.

- [ ] **Step 3: Write `cmake/Package.cmake`.** Only if `BUILD_APP` and `Qt6_VERSION VERSION_GREATER_EQUAL 6.8`:

```cmake
set_target_properties(app PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
install(TARGETS app RUNTIME DESTINATION bin)
install(FILES LICENSE docs/third-party.txt DESTINATION .)
qt_generate_deploy_app_script(TARGET app OUTPUT_SCRIPT deploy NO_TRANSLATIONS NO_COMPILER_RUNTIME
  POST_INCLUDE_REGEXES "libxcb-(cursor|image|render-util|util)" # a fresh Ubuntu does not have them
  DEPLOY_TOOL_OPTIONS --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
    --skip-plugin-types generic,networkinformation,tls,imageformats,iconengines)
install(SCRIPT ${deploy})
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
include(InstallRequiredSystemLibraries) # the C++ runtime, beside the program
```

  Then `CPACK_GENERATOR` `ZIP` or `TGZ`, `CPACK_PACKAGE_FILE_NAME` as above, `include(CPack)`. `DEPLOY_TOOL_OPTIONS` is only given on Windows.

- [ ] **Step 4: Write `docs/third-party.txt`:** Qt 6.8.3, LGPL-3.0, where its source is; nlohmann/json 3.12.0 with its MIT text.

- [ ] **Step 5: Pack and check on Windows.** Expected: PASS, and an archive below 20 MB. Look at the window once from the unpacked folder: icons and themes are as before, because `imageformats` is left out.

- [ ] **Step 6: Commit** "Pack the program for Windows and Linux"

### Task 3: Unsaved work survives a crash

**Files:**
- Create: `app/src/recovery.h`, `app/src/recovery.cpp`
- Modify: `app/src/main_window.h`, `app/src/main_window.cpp`, `app/src/editor.h` (`void markUnsaved() { undoStack_.resetClean(); }`), `app/src/main.cpp`, `app/CMakeLists.txt`, `tests/app_tests_main.cpp` (`QStandardPaths::setTestModeEnabled(true)`)
- Test: `tests/file_test.cpp`

**Interfaces:**
- Consumes: `io::toJson(doc)`, `io::fromJson(...)`, `Simulation::withSwitchPositions(doc)`, `Editor::documentChanged`, `Editor::modified()`
- Produces:

```cpp
// Keeps a copy of unsaved work. It knows no window and shows nothing.
class Recovery : public QObject {
public:
  struct Found { QString copy, original; QDateTime time; }; // `original` is empty if it was never saved
  Recovery(QString folder, std::function<std::string()> text, QObject *parent = nullptr);
  void changed(const QString &original); // writes 30 s later, unless a writing is waiting already
  bool writeNow();                       // false if it is not possible; never a message
  void forget();                         // after saving, or when the user does not want the changes
  static std::vector<Found> find(const QString &folder); // of programs that do not run any more, newest first
  static void remove(const Found &found);
};
// in MainWindow
Recovery &recovery();
void offerRecovery(); // asks for each one: "Open" or "Delete"
```

Each copy has three files with one random name: `.circuit` (as in a project, but with absolute paths of programs, because it lies in another folder),
`.path` (the original) and `.lock` (`QLockFile`, held while the program runs). The folder is `recovery` in `QStandardPaths::AppLocalDataLocation`.

- [ ] **Step 1: Write the failing tests** in `[files]`:

```cpp
TEST_CASE("work that was not saved is offered after a crash", "[files]") // drop two gates, writeNow(), copy the files
  // without .lock into a new folder: find() gives one; after "Open" the document is the same, editor().modified() is true
TEST_CASE("saving and leaving remove the copy", "[files]")      // the folder is empty after saveFile(), and after closing with "Discard"
TEST_CASE("a window that still runs keeps its copy", "[files]") // two windows, both writeNow(): find() gives none
TEST_CASE("a damaged copy gives a message", "[files]")          // half of the file: one message box, document unchanged, copy still there
TEST_CASE("a copy finds the program of its board", "[files]")   // project in a folder with "blink.ino": after "Open" programFiles().missing(board) is false
TEST_CASE("a folder that cannot be written disturbs nobody", "[files]") // a file has the name of the folder: writeNow() is false, no message box
```

- [ ] **Step 2: Build, see them fail** because `recovery.h` is missing.

- [ ] **Step 3: Implement `Recovery`** with `QSaveFile`, `QLockFile` and a single-shot `QTimer`.

- [ ] **Step 4: Connect it in `MainWindow`:** `documentChanged` calls `changed(path_)` if `editor_.modified()`. `saveFile()`, `showDocument()` and an accepted `closeEvent()` call `forget()`. `main()` calls
  `offerRecovery()` after `show()`, but not with `--check`. An opened copy gets the path of its original and `markUnsaved()`; then `writeNow()`, and only after that `remove()` of the old copy, so that a second crash loses nothing.

- [ ] **Step 5: Run** `ctest -R "app_files|app_ui|app_smoke"`. Expected: PASS. Then by hand: draw, wait 30 s, end the program in the Task Manager, start it again.

- [ ] **Step 6: Commit** "Keep a copy of unsaved work"

### Task 4: Name, icon and the first page (gate: the name)

**Files:**
- Create: `app/src/app_icon.h`, `app/src/app_icon.cpp` (`QIcon app::appIcon()`, drawn with `QPainter`), `app/icon/app.ico`, `app/icon/app.rc`, `docs/pictures/digital.png`, `docs/pictures/board.png`, `docs/start.md`
- Modify: `CMakeLists.txt` (name, version `0.2.0`), `app/CMakeLists.txt`, `app/src/main.cpp`, `README.md`, `CLAUDE.md`, `docs/*.md` where the name stands
- Test: `tests/polish_test.cpp`

- [ ] **Step 1: Write the failing test:** `appIcon()` gives a picture of 16, 32, 48 and 256 dots that is not empty, and `MainWindow` has it as `windowIcon()`.
- [ ] **Step 2: Draw the icon,** our own, readable at 16 dots. Save the four sizes as `app.ico` once with a small helper that is not kept.
- [ ] **Step 3: Change the name** in `CMakeLists.txt` to the one that the owner chose. `grep -rn CircuitLab` outside of `docs/superpowers` must then only find the entry in `docs/decisions.md` that explains the change. If the owner keeps the name, leave this step out.
- [ ] **Step 4: Write `docs/start.md`** for students, one page: download, "Extract all", start `bin\<name>.exe`, the message "Windows protected your PC" and why it comes (More info > Run anyway), on Linux `bin/<name>`, the first example. Put a link and the two pictures at the top of `README.md`, before everything about building.
- [ ] **Step 5: Run all tests** in Release and Debug. Expected: all pass. Commit "Give the program a name, an icon and a first page"

### Task 5: Both systems (gate: the owner says yes to pushing all local commits to `main`)

**Files:**
- Modify: `.github/workflows/ci.yml`

- [ ] **Step 1: Add to the job,** only for `release`: `cpack -C Release`, then `cmake -DARCHIVE=... -P tests/check_package.cmake`. On Linux run it with `xvfb-run -a`, and install `xvfb libxcb-cursor0` with apt first. Commit "Check the packages in CI".
- [ ] **Step 2: Ask, then push,** and read the result of all four jobs. Expected on Windows: green. On Linux errors are likely after 51 commits without a check.
- [ ] **Step 3: For each error on Linux** first find the cause (superpowers:systematic-debugging), then one commit for each cause. No test is weakened. Different last digits of `double` are possible: then the test compares with a tolerance that is
  written down with its reason in `docs/decisions.md`. Each further push needs no new question while it only repairs CI, if the owner agreed to that in step 2.
- [ ] **Step 4: Done when** all four jobs are green for the same commit.

### Task 6: The first version to download (gate: a second yes)

**Files:**
- Create: `.github/workflows/release.yml`, `docs/releasing.md`

- [ ] **Step 1: Write the workflow.** It starts with a tag `v*`, fails unless the tag is `v` + `PROJECT_VERSION`, builds Release on both systems, runs all tests, packs, checks the packages, and makes a **draft** with both archives and their SHA-256 sums (`gh release create --draft`). Only the last job has `contents: write`. Actions are pinned to commits, as in CI.
- [ ] **Step 2: Write `docs/releasing.md`:** raise the version, tag, wait, download both archives from the draft, start them, publish.
- [ ] **Step 3: Commit, ask, push the tag `v0.2.0`.** Expected: a draft with two archives.
- [ ] **Step 4: The owner publishes it,** not the agent, and gives the link to three to five students. Their first ten minutes decide what is repaired before phase 1.
- [ ] **Step 5: Bring `CLAUDE.md`, `docs/roadmap.md` and `docs/decisions.md` up to date.** Commit "Describe the first version"
