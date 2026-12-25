# Virtual Memory Simulator

**One trace. Four replacement rules. A different memory story.**

When a program requests a page, the simulator checks whether that page is already in a frame. If memory is full, the chosen policy decides which page leaves. This project makes that decision visible, one access at a time, and compares the policies on the same trace.

It is an operating-systems learning project: it simulates page replacement and includes a separate Linux memory probe. It is not a complete operating system or hardware memory manager.

## Explore the simulation

- The Tkinter desktop app accepts page references and a frame count, runs FIFO, LRU, Optimal, or Clock, and shows the frame state and hit/fault result after each access.
- The C11 command-line engine runs one policy or all four, prints an optional timeline, and writes CSV output.
- The benchmark scripts create repeatable sequential, random, and locality traces, compare eight frame counts, and draw SVG charts.
- The Linux `mmap` probe observes real process memory and kernel page-fault counters. Its measurements are separate from simulated page faults.

### The four policies

| Policy | Victim choice |
| --- | --- |
| FIFO | The page that entered memory first |
| LRU | The page that has gone unused for the longest time |
| Optimal | The page whose next use is farthest in the future; this requires the complete trace |
| Clock | A circular scan that gives recently referenced pages a second chance |

## Project map

```text
app/                 Tkinter interface and Python simulator
engine/src/          C11 simulator, GUI bridge, and Linux mmap probe
engine/scripts/      Benchmark generation and SVG charts
engine/tests/        C unit tests and Node.js integration checks
presentation/        Project presentation
dist/                Packaged Windows desktop app
```

## Run the desktop app

On Windows, launch the packaged app:

```powershell
.\dist\VirtualMemory.exe
```

To run from source, install Python 3.10 or newer with Tkinter:

```powershell
python app\main.py
```

The app uses the native C engine when it is available and falls back to the Python simulator when it is not. To rebuild the Windows app, install GCC and PyInstaller, then run:

```powershell
.\build_windows.bat
```

This builds the C tools in `build/` and writes the desktop app to `dist/`. Set `VM_BUILD_DIR` to use a different build directory.

## Build and run the C command-line simulator

On Linux, install GCC and run:

```sh
make
```

On Windows, `build_windows.bat` builds `build\vm_sim.exe`. Example commands:

```text
build/vm_sim --algorithm all --frames 2,3,4 --generate 1000 --pattern locality --pages 32 --seed 2026
build/vm_sim --algorithm fifo --frames 3 --trace trace.txt --timeline
```

On Windows, use `build\vm_sim.exe` in place of `build/vm_sim`.

## Reproduce the benchmarks

Build the simulator first and install Node.js. Then run:

```powershell
$env:VM_SIM_OUTPUT_DIR = "$env:TEMP\virtual-memory-simulation"
$env:VM_SIM_EXECUTABLE = "$PWD\build\vm_sim.exe"
node engine\scripts\run_benchmarks.js
node engine\scripts\plot_results.js
```

The runner uses a seed of 2026, 2,000 references per workload, 32 page IDs, and frame counts 2, 3, 4, 6, 8, 12, 16, and 32. It writes 96 rows to `results/benchmark.csv`; the charts go in `charts/`. Without `VM_SIM_OUTPUT_DIR`, outputs go to the system temporary folder.

For the generated locality trace at eight frames, the benchmark reports 597 FIFO faults, 423 LRU faults, 224 Optimal faults, and 515 Clock faults.

## Run the Linux memory probe

Build on Linux with `make`, then run the separate probe:

```sh
build/mmap_probe --pages 1024 --pattern random --seed 2026 --csv
```

The probe maps memory, touches one byte per system page, and reports elapsed time, minor and major fault deltas, and process memory figures. It is not part of the Windows desktop app.

## Verify the project

The C unit test can be compiled and run on Windows with:

```powershell
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Iengine\src engine\src\core\vm.c engine\src\algorithms\fifo.c engine\src\algorithms\lru.c engine\src\algorithms\optimal.c engine\src\algorithms\clock.c engine\tests\test_vm.c -o build\test_vm.exe
.\build\test_vm.exe
```

Run the CLI integration test after building `vm_sim.exe`:

```powershell
node engine\tests\test_cli.js
```

After generating benchmarks and charts, check their counts and invariants with:

```powershell
node engine\tests\validate_outputs.js
```

The desktop view supports up to 10,000 references per run and limits the displayed trace to 250,000 page/frame cells.

## Share the project

For GitHub, use this folder as the repository root. Keep the source directories, build files, README, presentation, and optionally `dist/VirtualMemory.exe`. The ignore rules leave out local builds, caches, Windows shortcuts, and the separate LMS submission ZIP.

For a course LMS, make a ZIP of the project folder and include the presentation from `presentation/`.
