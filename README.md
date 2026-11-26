# taskview

A pure C Windows Task Manager terminal TUI (`taskview.exe`) using only standard C11 and the Win32 API (zero external dependencies).

## Features
- **Processes**:
  - Live CPU %, Memory (Active/Private WS, Working Set, Peak WS, Commit, Paged/Non-Paged Pool), Page Faults & PF Delta, Disk B/s, I/O counts & bytes, Publisher, Description, User, Session, Priority, Handles, Threads, GDI/USER Objects, Architecture, Elevation, UAC Virtualization, Efficiency Mode, Parent PID, Image Path, and Command Line (**37 columns**, all toggleable).
  - Real-time **Search** (`/`) across Name, PID, and Publisher, with scope cycling (`F4`) and inline prefixes (`name:`, `pid:`, `pub:`, `user:`).
  - **Quick Filters** (`f`): All, Apps, Background, Windows, Active CPU (>0.1%), Suspended, Elevated.
  - **Sorting** (`s` picker, `r` reverse) on any column.
  - **Column Hiding** (`c` modal to show/hide any of the 37 columns, `Left`/`Right` horizontal scroll).
  - **End Task** (`Del` or `k`): Terminate Process, Terminate Process Tree, or Graceful Close (`WM_CLOSE`).
  - **Process Inspector** (`Enter` or `i`).
- **Performance Monitoring** (`[2]`):
  - Overview 2x2 live block-chart dashboard (CPU, Memory, Disk, Network & GPU).
  - Detailed sub-views (`Left`/`Right`): CPU + per-logical-core bars, Memory breakdown, Disk + logical volumes, Network + active adapters.
- **Startup Apps** (`[3]`):
  - Enumerates `HKCU\Run`, `HKLM\Run`, `HKLM\WOW6432Node\Run`, User Startup folder, and Common Startup folder.
  - Reads and toggles Enabled/Disabled status via Windows `StartupApproved` registry keys (`Space`/`Enter`), with search (`/`), sorting (`s`/`r`), and Publisher resolution.

## Build
```bat
build.bat
```
Or with `mingw32-make`:
```bat
mingw32-make
```

## Run
```bat
taskview.exe
taskview.exe --self-test
```

## Keybindings
| Key | Action |
|---|---|
| `1` / `2` / `3` / `Tab` | Switch tabs (Processes / Performance / Startup Apps) |
| `/` | Search (supports `name:`, `pid:`, `pub:`, `user:`) |
| `F4` | Cycle search scope (All / Name / PID / Publisher) |
| `f` | Cycle quick filter preset |
| `s` / `r` | Sort column picker / Reverse sort direction |
| `c` | Column visibility picker (all 37 columns) |
| `Left` / `Right` | Scroll columns horizontally (or switch Performance sub-views) |
| `Enter` / `i` | Inspect process (Processes) or toggle item (Startup Apps) |
| `Del` / `k` | End Task confirmation modal |
| `p` / `F5` | Pause / Force refresh |
| `?` / `F1` | Help |
| `q` | Quit |
