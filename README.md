# Road Rash 64 Editor

A map editor for **Road Rash 64** (USA) on the Nintendo 64, for Android and Windows. Both are native programs built from the same C++ code.

- **Objects:** add, move, turn, swap, copy and delete roadside objects (176 types)
- **Weapons:** move, swap and delete pickups
- **Races:** move starts and finishes, change their direction, rename all 58 races
- **Terrain, surfaces, textures:** shape the ground, set how it behaves, use your own images
- **Paths:** move the points that races follow

It saves a playable ROM, a `.bps` patch with only your changes, or a project file. Projects also open in the browser version.

You need your own Road Rash 64 (USA) ROM (`.z64`, `.n64`, `.v64` or `.zip`). This project contains no game data; please don't commit a ROM.

## The ROM

The editor was made and tested with the US release of Road Rash 64, the dump below. It checks
that the data it edits is where the US version keeps it, so other regions and heavily modified
ROMs are refused when you open them.

| | |
|---|---|
| Game | Road Rash 64 (USA) |
| Internal name | `ROAD RASH 64` |
| Game code | `NROE` (revision 0) |
| Size | 32 MB (33,554,432 bytes, 256 Mbit) |
| Header CRCs | `F050746C` / `247B820B` |
| MD5 | `28c2373f6d831eec81f6146a809e701b` |
| SHA-1 | `87727a298f583ec8325f5655088ff21e37b335b2` |
| SHA-256 | `74e49e863484b5d17dcbe3891b99f2cafe3cf7511aa1dc5427022f699301db73` |
| CRC32 | `600b3988` |

The checksums are for the big-endian (.z64) byte order. Byte-swapped (.v64) and little-endian
(.n64) dumps, and zips holding one, also open: the editor converts them to .z64 first, so the
same dump in another byte order shows different checksums in other tools but works. ROMs saved
by the editor are .z64, with the header CRCs updated, so their checksums differ from the above.

## Download and run

- **Android 8.0 or later:** download [RR64-Editor-Android-1.0.1.apk](downloads/RR64-Editor-Android-1.0.1.apk) and install it.
- **Windows 7, 8.1, 10 or 11:** download [RR64-Editor-Windows-1.0.1.zip](downloads/RR64-Editor-Windows-1.0.1.zip), unzip it and run `RR64 Editor.exe`. On 32-bit Windows, use the one in the `32-bit` folder. There is nothing to install.

## Building (Linux, or Ubuntu under WSL)

- Android: `ANDROID_SDK_ROOT=/path/to/sdk ./build_android.sh` (JDK, build-tools 35, platform 34, NDK r27)
- Windows: `./build_windows.sh win64` or `win32` (MinGW-w64)


## What's in src

| File | What it does |
|---|---|
| `core.cpp` | Reads the ROM, rebuilds its tables and checksum, patches, projects |
| `app.cpp` | The map view, tools and panels |
| `gfx_es.cpp`, `gfx_gl1.cpp` | Drawing with OpenGL ES 3 (Android) and OpenGL 1.1 (Windows) |
| `main_android.cpp`, `main_win.cpp` | The app shells |

`test/coretest.cpp` checks the core on a ROM. `test/uitest.cpp` runs the interface without a screen.

## Limits found in the game

- One area holds at most 32 objects.
- A race's finish must be on its road line, ahead of the start, or the game freezes. The editor snaps to that line.
- Carnage and Terminal Ride use a different layout, so their start and finish are locked.

## Licence

MIT, see `LICENSE`. Third-party parts keep their own licences: Dear ImGui, miniz (MIT), stb_image (public domain / MIT), Barlow font (SIL OFL 1.1). Map format notes by shygoo (rr64project). This is an unofficial fan tool, not connected with the makers or owners of Road Rash.
