# ADR-0019. Diagnostics, and where mm6r writes

- **Status:** accepted (the user's decision)
- **Date:** 2026-12-28
- **Amends:** ADR-0017 (where mm6r writes when the game's folder may not be written)

## Context

The first crash reports of the beta came as photos of the console: a player's game fell back to OpenGL and a shader did not compile there. The program wrote nothing to a file, caught no crash and did not say which build it was (every beta said 0.9.0). Players do not use command-line options, and a console window over the game is not wanted. The game may lie in `Program Files`, where a program without rights of an administrator may not write; the original then writes into Windows' VirtualStore, and mm6r has to see its saves and settings there.

## Decision

- **Version.** The build writes the commit's short hash and date into the program (`core::versionText`: `0.9.0 (ee2247be, 2026-12-28)`, a `+` after the hash for a working copy with changes). It is the first line of the log, in every crash report and in the window's title (not on the screens: the user's decision).
- **No console.** On Windows the program is one of windows: a double click opens the game alone. Started from a terminal it writes the log there; `--console` opens a console of its own (for us).
- **Log.** `mm6r.log` is always written, each line at once; the run before stays as `mm6r.old.log`. It names the system, the graphics cards with their drivers, each graphics API tried and the one that started, the game's folder and the places written to. The last lines are kept in memory too, for crash reports.
- **Crash report.** An exception of the system no code handles, `std::terminate`, `abort`, the C runtime's invalid parameter and pure call, the signals of a fault elsewhere, and bgfx's fatal errors write `mm6r-crash-<date>_<time>.txt` (local time): what crashed and where (module+offset, read with the PDB of that build), the version, the time, the stack, the notes the game keeps (system, graphics, game folder, where the party is) and the last 200 lines of the log. The last 10 reports are kept. A window then says where the report is, or holds its text when it could not be written; on Windows the program's own windows are minimized first and the message stays on top, so that a full screen game does not hide it behind a frozen picture. Its words come from `lang/`.
- **Graphics.** The APIs are tried in turn, Direct3D 12, Direct3D 11, Vulkan, OpenGL on Windows, and the log says which does not start. `--renderer=d3d12|d3d11|vulkan|opengl|metal` takes one alone (for us, to reproduce a player's case). `--card=N` draws on the N-th card of the log's list (Direct3D, Vulkan). Players need no options: every option but `--renderer` (kept to help a player whose API fails) and the game's folder is in local builds alone (`MM6R_DEVELOPER_OPTIONS`, on in the `dev` and `release` presets, off in `ci`, whose build players get).
- **Where mm6r writes.** Its own files (the log, crash reports beside the program; the images made once and the notes of F6 and of slow frames in `mm6r\`) go there when it may be written, else into `%LOCALAPPDATA%\mm6r`, and nowhere else: no temporary or system folders. The program asks for no rights of an administrator (the linker's manifest, `asInvoker`), so Windows never asks the player.
- **Files shared with the original.** The saves and `mm6.ini` are written where the original writes them: in the game's folder when it may be written; else in VirtualStore (`%LOCALAPPDATA%\VirtualStore\` and the folder's path without its drive), each file read from there if there, else from the game's folder, as Windows shows them to the original (`app::SharedFolder`). The two games see each other's saves both ways.

## Consequences

- A player sends one file; the version in it says which build, without asking.
- Started from PowerShell, a program of windows does not hold the prompt: checks that run mm6r wait for it with `Start-Process -Wait`.
- Linux and macOS write the same report from the signals; their stack is module+offset by `dladdr`. A stack overflow on Windows may leave no report (the handler has no stack left).
- The PDB of a release (MSVC's Release with `/Z7` and `/DEBUG`, only its name in the program) is kept by CI with the program and put by the release into a draft `symbols-<tag>` that players do not see, to read the offsets of its reports (`release.md`).
