# CircuitLab

A free desktop circuit simulator for students, for Windows and Linux.
Digital logic comes first; microcontrollers and IoT are planned later.

**Status:** early development. The simulation engine works and is tested, but it
is not connected to the user interface yet: the program opens an empty window. See [CLAUDE.md](CLAUDE.md) for the full brief and the
milestones, and [docs/decisions.md](docs/decisions.md) for design decisions.

## Build

You need CMake 3.25+, Qt 6.4+ (Widgets) and a C++20 compiler. The first
configure downloads Catch2.

### Windows

Install Visual Studio 2022 with "Desktop development with C++" and Qt for
MSVC 2022 64-bit. In a "Developer PowerShell for VS", with your own Qt path:

```powershell
cmake --preset windows -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build --preset windows-release
ctest --preset windows-release
.\build\windows\app\Release\CircuitLab.exe
```

### Linux (Ubuntu 24.04)

```bash
sudo apt install g++ cmake ninja-build qt6-base-dev
cmake --preset linux
cmake --build --preset linux-release
ctest --preset linux-release
./build/linux/app/Release/CircuitLab
```

### Engine only, without Qt

Add `-DBUILD_APP=OFF` to the configure command.

## License

[GPL-3.0-or-later](LICENSE)
