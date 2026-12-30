# NabdCircuit

A free desktop circuit simulator for students, for Windows and Linux.
Digital logic came first, and analog circuits are being added step by step;
IoT has begun with the ESP32 family and the usual sensors (docs/iot.md).

**Status:** early development. Circuits can be drawn, work live, and can be
saved and opened again.
See [CLAUDE.md](CLAUDE.md) for the full brief and the
milestones, [docs/decisions.md](docs/decisions.md) for design decisions, and
[docs/library.md](docs/library.md) for the components that exist and are missing.

## Drawing a circuit

To start with a finished circuit, open one under File > Examples.

- Drag components from the list, or search and press Enter.
- Click a pin, then click another pin or a wire. Clicks on empty places add
  corners. Dragging from pin to pin works too.
- Drag a part of a wire to move it sideways.
- Click the title of a group in the list to open or close it.
- Latches, flip-flops, registers and counters start unknown (X). Give them a reset
  or a value first.
- The chips of the 74 and 4000 series have the pins of the real ones. VCC and GND may stay open.
- The group "Digital lab kit" holds the usual chips of a first course. The search also knows names such as 74LS08.
- A hex key pad is used by clicking its keys. The bytes of a ROM or data sequencer are changed with F3 or a double-click.
- Open-collector outputs need a pull-up resistor to give a 1.
- Simulation > Timing diagram shows the signals over time.
- The groups "Electronics: diodes", "Electronics: transistors" and "Electronics: op-amps" under File > Examples have the circuits of a first course.
- A wire can show a voltage below zero: it is counted from Ground, so put Ground where your calculation has 0 V, with a bridge rectifier at its minus
  output. The voltage of a part is counted from the pin with the small + to the other one; turn the part to count the other way.
- Analog circuits: a Ground symbol is needed, because voltages are counted from there. Values such as
  `10k`, `4.7k` or `12V` are changed with F3 or a double-click. Click along a potentiometer to move
  its slider. Voltmeters go across a part, ammeters into the line. Point at a part to see its voltage,
  current and power.
- Simulation > Curves shows voltages and currents over time. Voltmeters and ammeters are in it by
  themselves; select a wire or a part and press Shift+T to add it. Turn the wheel to zoom, drag to look
  back, and click to set a marker: the distance from it is shown as time and as frequency.
- An LED with two pins shines with its current and needs a resistor: a message comes when a real one
  would break. Its forward voltage decides its color.
- Transistors: point at one to see its voltages and currents (VBE, VCE, IB, IC or VGS, VDS, ID). NPN and
  N-channel have the emitter or source at the bottom, PNP and P-channel on top.
- "Analog time per second" is the slow motion for fast circuits. Automatic fits the slowest wave.
- Analog and digital parts can be wired together. A digital output gives 0 V or 5 V behind 50 Ω and
  stands 40 mA. An input reads 1 above 3 V and 0 below 2 V, and in between it keeps its level.
  Point at such a wire to see both. Try File > Examples > Digital with analog.
- Sensors have a slider for what they feel: light, temperature, moisture and more. Click along it. Reed, Hall, tilt
  and motion sensors change with a click; hold the push button, touch and vibration sensor down.
- A fuse that melted is replaced by Simulation > Reset. Try File > Examples > Sensors and outputs.
- Boards with a program: place an ESP32 and double-click it to choose an `.ino` file, or let it make one. Write it in Visual
  Studio Code or any other editor: each time you save, the board starts with the new version. The Board panel shows mistakes with
  their line, and what the program sends with `Serial.print()`. Try File > Examples > Boards with a program.
  A program can have several files and tasks. [docs/programs.md](docs/programs.md) lists what programs can use.
- Sensors and chips for programs (BME280, DHT22, MCP3008 and more, in five groups) are wired to a board and read with their usual libraries, which are built in.
  Each has a slider for everything it feels, and its light shows that it has power. Two of a kind on one I²C bus
  need different addresses: double-click one. Try File > Examples > Sensors with a program, "Movement, weight and weather with a program", and "Serial ports, SPI and more pins".
- The second tab of the Board panel, "Messages on the wires", lists what goes over I²C, SPI and serial ports.
- A rotary encoder turns by one step with each click at its arrows. A click at the knob presses its button, the next one lets it go.
- OLEDs, LCDs, colour displays, digits, LED matrices and LED strips show what a program writes on them. Try File > Examples > Displays with a program.
- What a program keeps on an SD card, in a memory chip or in the board is still there after a reset. The tab "Stored data" shows it.
  Try File > Examples > Clocks and storage with a program.
- Servos and stepper motors show where they stand, and motors that turn without end show their speed; the slider of a stepper motor is its load. Drivers such as L298N or A4988 join them to a
  board. Point at one that does nothing to see why. Try File > Examples > Motors with a program.
- Boards talk to each other over Wi-Fi, MQTT, HTTP and ESP-NOW inside the program; nothing reaches the real internet. Place a router, and an MQTT broker or a web server, and
  double-click them for names and passwords. The parts of the dashboard show what arrives and send values. The Network panel lists all messages and has a small
  browser for the pages of a board. Try File > Examples > Boards in a network.
- Press F2 to name the selected component. The right mouse button opens a menu.
- Gates with 3, 4, 6 and 8 inputs are at the end of the list.

The circuit runs while you draw it. Click a switch to change it, or hold a push
button down. Lines show the value of each wire: `0` thin, `1` thick, `Z` (not
driven) dotted, `X` (unknown or conflict) dashed.

| Key | Action |
|---|---|
| Ctrl+N, Ctrl+O | New project, open a project |
| Ctrl+S, Ctrl+Shift+S | Save, save as |
| F1 | List of all keys |
| F2 | Name the selected component |
| F3 | Edit the value of an analog part, the data of a ROM or data sequencer, or the program of a board |
| F5 | Run or pause |
| F6 | Pause and go to the next change |
| F7 | Reset |
| Enter | Use the selected switches, buttons, key pads and potentiometers |
| T, G, B | Timing diagram, curves of voltage and current, board with its serial monitor |
| N | Network panel: messages and browser |
| Shift+T | Show the selected wire or part there |
| W | Wire tool: also start a wire on another wire |
| R, Shift+R | Rotate |
| ] and [ | More or fewer gate inputs |
| Arrow keys | Move the selection by one step |
| Delete | Delete the selection |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+A | Cut, copy, paste, select all |
| Ctrl+F | Search components |
| F, Ctrl+0 | Fit the circuit, normal size |
| Mouse wheel | Zoom |
| Middle button, or Space and drag | Pan |
| Esc | Cancel the wire, leave the wire tool, clear the selection |

## Build

You need CMake 3.25+, Qt 6.4+ (Widgets) and a C++20 compiler. The first
configure downloads Catch2 and nlohmann/json.

### Windows

Install Visual Studio 2022 with "Desktop development with C++" and Qt for
MSVC 2022 64-bit. In a "Developer PowerShell for VS", with your own Qt path:

```powershell
cmake --preset windows -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build --preset windows-release
ctest --preset windows-release
.\build\windows\app\Release\NabdCircuit.exe
```

### Linux (Ubuntu 24.04)

```bash
sudo apt install g++ cmake ninja-build qt6-base-dev
cmake --preset linux
cmake --build --preset linux-release
ctest --preset linux-release
./build/linux/app/Release/NabdCircuit
```

### Engine only, without Qt

Add `-DBUILD_APP=OFF` to the configure command.

## License

[GPL-3.0-or-later](LICENSE)
