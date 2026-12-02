# system watch
A terminal system monitor and interactive process manager for Linux, written
from scratch in C++20 with ncursesw. It reads metrics directly from `/proc` and
`/sys`, draws a live dashboard, and lets you search, sort, inspect, and kill
processes without leaving the terminal.
```
+ system-watch  workstation  Ubuntu 26.04 LTS             6.17.0 x86_64 +
| up 2d 04:17:03   load 0.42 0.51 0.48   proc 421   sample 3.2ms          |
+-- CPU 16C/32T 4.21GHz ---------+-- MEMORY -----------------------------+
| |||||||||||||||||||||| 42.1%   | ##########..............  61.2%       |
| USR 24.1  SYS 9.8  IO 0.4 ...  | Used 9.8 GiB / 16.0 GiB                |
| C00 18%  C01 44%  C02 71% ...  | Available 5.2 GiB  Swap 0.4 / 8.0 GiB  |
+-- GPU 1/1 ----------------------+-- NETWORK 1/3 -----------------------+
| |||||||||||||||||||||||| 67%   | * eth0  UP  R 2.4M/s  T 180K/s       |
| UTIL 67%  TEMP 54C  PWR 42W    |   down/up totals, errors, drops        |
+-- DISK I/O 2 dev ---------------+---------------------------------------+
| * nvme0n1  R 12M/s  W 3M/s     |                                       |
+-- PROCESSES  CPUv ------------------------------------------------+
| PID     USER      CPU%   MEM%   RES      COMMAND                       |
| 18422   alice     12.4    2.1   340M     firefox                       |
| 1201    root       3.0    0.8   128M     /usr/lib/systemd/systemd      |
+--------------------------------------------------------------------+
| F1 Help  F2 Settings  F3 Search  F4 User  F5 Tree  F6 Sort  F9 Kill  |
| Space Details  Tab Panel  F10 Quit                                   |
+--------------------------------------------------------------------+
```
The drawing above is illustrative; the real application uses color, borders,
bars, and Unicode glyphs (or an ASCII fallback).

## Features
- CPU: aggregate and per-core utilization, user/system/nice/iowait/IRQ
  breakdown, load average, logical and physical core counts, average
  frequency, and a scrollable per-core grid.
- Memory: used/available/free/cached/buffers/active/inactive/swap, a
  segmented usage bar, and exact values in binary units.
- GPU: optional NVIDIA NVML and AMD/Intel sysfs providers with utilization,
  VRAM, temperature, power, and clocks when the driver exposes them.
- Network: per-interface RX/TX rates, packet rates, cumulative totals, errors,
  drops, link state, loopback/virtual filtering, and interface hiding.
- Disk I/O: per-device read/write rates, IOPS, busy percentage, and cumulative
  bytes. Partition and virtual-device selection never double counts parent and
  child counters.
- Processes: live CPU and memory percentages, user, state, priority, nice,
  resident/virtual memory, CPU time, sorting on every field, filtering,
  search, tree view, thread view, kernel-thread toggle, details overlay, and
  confirmed SIGKILL.
- Live settings overlay and a TOML configuration file in the XDG config
  directory. Configuration warnings are shown in the UI and written to the
  log.
- Adaptive layout and process columns for narrow terminals, with a clear
  minimum-size message.
- Non-blocking sampling thread; one failed collector never prevents the rest
  of the dashboard from starting or updating.
Colors follow one scheme throughout: CPU is blue, memory is green, GPU is
purple, receive/read is green, transmit/write is blue, warnings are yellow, and
critical values are red.

## Requirements
- Linux with `/proc` and `/sys` (the application is Linux-specific).
- A C++20 compiler (tested with GCC 15 on Ubuntu 26.04).
- CMake 3.20 or newer and a build tool such as Ninja or Make.
- ncursesw (the wide-character ncurses library) and pkg-config.
- GoogleTest for the test suite (system package or CMake FetchContent fallback).
- A UTF-8 locale for Unicode glyphs. `--ascii` is available otherwise.
On Debian/Ubuntu:
```sh
sudo apt install build-essential cmake ninja-build libncurses-dev libgtest-dev pkg-config
```

## Build
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```
The executable is `build/system-watch`.
Two helper scripts wrap the common operations:
```sh
./clean.sh              # remove build/
./build.sh              # configure, build, and run tests
./build.sh --no-tests   # configure and build only
./build.sh --werror     # build with warnings as errors
./build.sh --clean -j 8 # clean first, then build with 8 jobs
```
Run `./build.sh --help` for build types, generators, custom build
directories, and extra CMake arguments. Both scripts also honor `BUILD_DIR`.
To treat compiler warnings as errors without the helper script:
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DSYSTEM_WATCH_WERROR=ON
cmake --build build
```

## Run
```sh
./build/system-watch
```
Useful command-line options:
```text
-c, --config PATH       Load configuration from PATH
-i, --interval MS       Sampling interval, 250-60000 (default 1000)
    --no-gpu            Disable GPU collection and panel
    --no-network        Disable the network panel
    --no-disk           Disable the disk I/O panel
    --no-color          Disable colors
    --ascii             Use ASCII instead of Unicode glyphs
    --unicode           Force Unicode glyphs
    --log-level LEVEL   debug, info, warn, or error
-h, --help              Show help
-V, --version           Show version
```
`--help` and `--version` print to standard output and exit without starting
the TUI.

## Keyboard controls
| Key | Action |
| --- | --- |
| Up / Down | Move the process selection; scroll CPU cores |
| Left / Right | Cycle GPU, network, or disk selection |
| PgUp / PgDn | Page through processes or CPU cores |
| Home / End | Jump to the first or last process |
| Tab / Shift-Tab | Switch between processes and dashboard panels |
| F1 or `?` | Help |
| F2 or `o` | Settings (threads, kernel threads, GPU, loopback, Unicode, colors, compact mode) |
| F3 or `/` | Search command, user, PID, or PPID |
| F4 or `u` | Filter by user |
| F5 or `t` | Toggle process tree |
| F6 or `s` | Sort menu; `r` reverses the current direction |
| Space or Enter | Process details |
| F9 or `k` | Send SIGKILL after confirmation |
| `p` | Pause/resume display updates |
| `U` | Restore hidden network interfaces |
| `h` | Hide the selected network interface (network panel focused) |
| F10 or `q` | Quit |
Inside the settings overlay, Up/Down selects a row, Enter/Space toggles it,
`s` saves the current settings to the active configuration file, and Esc
closes the overlay. Settings apply immediately for the running session.
SIGKILL is irreversible, so the application always asks for confirmation. It
refuses to kill PID 1 and itself. Killing other processes still depends on the
usual Linux permission rules (normally root or the process owner).

## Configuration
The default path is `$XDG_CONFIG_HOME/system-watch/config.toml`, usually
`~/.config/system-watch/config.toml`. A missing default file is not an error:
built-in defaults are used. An explicitly requested file that cannot be read
produces a warning.
Start from the example:
```sh
mkdir -p ~/.config/system-watch
cp config/default.toml ~/.config/system-watch/config.toml
```
The parser supports TOML sections, quoted strings, integers, booleans, and
comments. It intentionally does not implement arrays, inline tables, or
multi-line values. Unknown keys and malformed values are reported; valid keys
are validated and clamped where appropriate.
Example:
```toml
[general]
refresh_interval_ms = 1000
theme = "dark"
show_gpu = true

[processes]
default_sort = "cpu"
show_threads = false
show_kernel_threads = true

[network]
show_loopback = false
show_virtual_interfaces = true

[disk]
show_partitions = false
show_virtual_devices = false

[gpu]
enabled = true
preferred_device = 0

[ui]
use_unicode = true
compact_mode = false
color = true
```

`theme` accepts `dark`, `light`, or `mono`. Sort names accept `cpu`, `memory`,
`res`, `virtual`, `pid`, `user`, `priority`, `nice`, `state`, `cpu_time`, and
`command` (plus a few short aliases such as `mem` and `rss`).
CLI options override the corresponding configuration values for that run.
Settings changed interactively are not written to disk unless you press `s`
in the settings overlay.

## GPU support
GPU collection is optional and never blocks startup.
- **NVIDIA:** `libnvidia-ml.so.1` is loaded dynamically with `dlopen`, so
  system-watch does not need CUDA or NVML development headers at build time.
  The library must be installed at runtime (normally with the proprietary
  driver).
- **AMD:** values are read from the `amdgpu` DRM sysfs interface, including
  `gpu_busy_percent`, `mem_info_vram_total`, `mem_info_vram_used`, hwmon
  temperature/power, and active DPM clocks.
- **Intel:** values are read from DRM sysfs where the kernel exposes them,
  including `gpu_busy_percent`, hwmon temperature/power, and available
  frequency files.
Only values actually exposed by the driver are shown. Unsupported metrics are
displayed as `N/A` rather than estimated. If a provider is missing or fails,
the provider status is shown in the GPU panel and the rest of the application
continues normally. Use `--no-gpu` or `[gpu] enabled = false` to skip GPU
collection entirely.

## Install
```sh
sudo cmake --install build
```
By default this installs the executable to `/usr/local/bin`, the example
configuration to `/usr/local/share/system-watch/default.toml`, and the manual
page to `/usr/local/share/man/man1/system-watch.1`. Override the prefix with
`-DCMAKE_INSTALL_PREFIX=...` at configure time.

## License
MIT. See [LICENSE](LICENSE).
