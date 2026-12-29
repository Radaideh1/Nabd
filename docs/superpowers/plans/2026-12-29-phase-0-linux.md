# Phase 0: Linux Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The program has its new name, NabdCircuit, and builds and passes all tests on Windows and Linux for the same commit.

**Architecture:** Nothing new is built. The four jobs that exist in `.github/workflows/ci.yml` (Windows and Linux, Debug and Release) are the proof.

**Tech Stack:** C++20, Qt 6.8.3, CMake, Catch2, GitHub Actions on Ubuntu 24.04 with GCC.

**Spec:** [docs/roadmap.md](../../roadmap.md), phase 0, and [CLAUDE.md](../../../CLAUDE.md).

## Global Constraints

- "Runs on **Windows and Linux**." Warnings are errors in CI.
- "Never weaken or delete a test just to make it pass."
- **Gate:** the first push needs the owner's yes. The repository is public, so the pushed work is public too.

## Review Focus

1. A project saved before the new name still opens: files keep the ending `.circuit` and `formatVersion`. *(Task 1)*
2. The last digits of a `double` differ between compilers: results stay within the tolerance that each test names. *(Task 2)*
3. File names on Linux distinguish `Blink.ino` and `blink.ino`. *(Task 2, group `[files]`)*
4. Visual Studio Code is found on Linux through `PATH`. *(Task 2, group `[boards-ui]`)*
5. A theme chosen before the new name is lost once, because the settings lie in a folder with the name. Nobody else has the program yet, so nothing is moved.

### Task 1: The name

**Files:** Modify `CMakeLists.txt` (`APP_DISPLAY_NAME`), `README.md`, `CLAUDE.md`, `docs/decisions.md`, `docs/iot.md`, `docs/programs.md`, `docs/roadmap.md`

- [x] **Step 1:** Set `APP_DISPLAY_NAME` to `NabdCircuit`. Replace the old name in the documents. Add an entry to `docs/decisions.md`: circuitlab.com is an existing simulator.
- [x] **Step 2:** `grep -rn CircuitLab --exclude-dir=build --exclude-dir=.git .` finds only that entry, the road map and `docs/superpowers/`.
- [x] **Step 3:** Run all tests in Release and Debug on Windows. Expected: all pass, and the window has the new name. The file test that keeps a version 1 project passes unchanged.
- [x] **Step 4:** Commit "Call the program NabdCircuit"

### Task 2: Linux (gate: the owner's yes to the push)

- [x] **Step 1:** Push `main` and read the result of all four jobs.
- [x] **Step 2:** For each error find the cause first (superpowers:systematic-debugging), then make one commit for it. A tolerance is only widened when the difference is explained in `docs/decisions.md`.
- [x] **Step 3:** Push the repairs until all four jobs are green for the same commit. The yes of step 1 covers these repairs only if the owner said so.
- [x] **Step 4:** Write into `CLAUDE.md` and `docs/roadmap.md` which commit passed on both systems.
