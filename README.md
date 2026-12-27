# Nightsweep

A purple and black Windows optimiser, written in C++ with Dear ImGui.

## Download
Get the latest version from [Releases](https://github.com/bmxx2500/Nightsweep/releases/latest), unzip it and open `Nightsweep.exe`. It needs 64-bit Windows 10 or 11.

It scans first, shows what it found and only clears what you tick and confirm.

## Build and run
- **Visual Studio:** open `Nightsweep.sln`, choose **Release** and **x64**, then press F5. The program is saved as `build-vs\Release\Nightsweep.exe`.
- **Without opening Visual Studio:** run `build.bat`. The program is saved as `build\Nightsweep.exe`.

Needs Visual Studio with "Desktop development with C++" and the v145 tools (Visual Studio 2026).

## Where things are
| Folder | What's in it |
|---|---|
| `src` | `clean`, `storage`, `games`, `startup`, `tweaks`, `sysinfo` and `history` do the work; `ui` and `widgets` draw the app |
| `tests` | Safety tests that only use dummy files. Run `Tests.exe <an empty folder>` |
| `vs` | Visual Studio project files |
| `third_party/imgui` | Dear ImGui 1.93.1 (MIT licence) |

## Safety rules in the code
- Clean-up only deletes inside a fixed list of cache folders (`SafeRoot` in `src/clean.cpp`) and never follows links out of them.
- Temporary files from the last day are always kept.
- Every clean-up is saved in `%LOCALAPPDATA%\Nightsweep\history.log`, on this PC only.
- Your own files go to the Recycle Bin, never straight to deletion.
- Boost remembers each setting before changing it, so it can be put back.
- It never offers to turn off Windows Security.
