# PLAN: Console widgets — Table and TextWindow

## Goal
Reusable, platform-independent console widgets so tables and framed text windows
render correctly by construction, ending the hand-built escape-string alignment
bugs seen in the console demo. Scope confirmed by owner: widgets + ConsoleDemo
migration (no reference pages yet — existing OSAL pages remain separate debt).

## Deliverables
1. `Engine/OSAL/OSConsoleWidgets.h/.cpp` — `OS::Console::Window`, `OS::Console::Table`
   - Window: absolute position/size, Single/Double/None border, title in frame,
     relative WriteAt with UTF-8-aware clipping, interior Clear.
   - Table: columns (width, left/right align), rows of cells (text + optional color),
     Single/Double border, Render(col,row) draws frame+header+rows with guaranteed
     junction columns; SetCell for live updates.
2. `Engine/OSAL/CMakeLists.txt` — add the pair.
3. ConsoleDemo migration: banner scene into a titled Window; capabilities scene
   onto Table; process monitor onto Table with per-cell colors and a right-aligned
   elapsed column.
4. OSConsoleTest testlet: render a table and a window, capture via CaptureScreenText,
   assert junction columns align and clipping keeps the frame intact.

## Verification
- Gates (comments/blank_lines/includes/layout) on touched files.
- Dev build; full EngineTest suite.
- PTY run of --consoledemo decoded through the ANSI emulator: every vertical rule
  and junction on the same column in both tables; window frame intact.
