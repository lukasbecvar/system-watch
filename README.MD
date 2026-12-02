# system watch
A terminal system monitor and interactive process manager for Linux, written
from scratch in C++20 with ncursesw. It reads metrics directly from `/proc` and
`/sys`, draws a live dashboard, and lets you search, sort, inspect, and kill
processes without leaving the terminal.

## Features
- CPU: aggregate utilization, per-state breakdown, load average, logical and
  physical core counts, average frequency, and package temperature when exposed
  through hwmon or thermal zones.
- Memory: used/available/free/cached/buffers/active/inactive/swap, a usage
  bar that is green below 70%, orange from 70%, and red from 90%, an optional
  reclaimable-cache segment, and exact values in binary units.
- GPU: optional NVIDIA NVML and AMD/Intel sysfs providers with utilization,
  VRAM, temperature, power, and clocks when the driver exposes them.
- Network: per-interface RX/TX rates, packet rates, cumulative totals, errors,
  drops, link state, loopback/virtual filtering, and interface hiding.
- Disk I/O: per-device read/write rates, IOPS, busy percentage, cumulative
  bytes, and filesystem space usage from mounted filesystems. Partition and
  virtual-device selection never double counts parent and child counters.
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
| Up / Down | Move the process selection |
| Left / Right | Cycle GPU, network, or disk selection |
| PgUp / PgDn | Page through processes |
| Home / End | Jump to the first or last process |
| Tab / Shift-Tab | Switch between processes and dashboard panels |
| F1 or `?` | Help |
| F2 or `o` | Settings (refresh interval, threads, kernel threads, GPU, loopback, Unicode, colors, compact mode, reclaimable cache) |
| F3 or `/` | Search app, command, user, PID, or PPID |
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
and Left/Right changes the refresh interval. `s` saves the current settings to
the active configuration file, and Esc closes the overlay. Settings apply
immediately for the running session.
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

[memory]
show_reclaimable_cache = false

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

A short alias `sysw` is provided as a symlink to `system-watch`, so both
`system-watch` and `sysw` run the same binary (`sysw --version`, etc.).

### DEB / RPM packages
CPack is configured, so you can build distributable packages locally:
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cpack --config build/CPackConfig.cmake -B build/packages -G DEB   # Debian/Ubuntu
cpack --config build/CPackConfig.cmake -B build/packages -G RPM   # Fedora/RHEL (needs rpmbuild)
```
A GitHub Actions workflow (`.github/workflows/release-packages.yml`) runs on
`release` (type `created`), builds with warnings as errors, runs the test
suite, builds both a `.deb` and an `.rpm`, and attaches them to the release
(`softprops/action-gh-release`). Create a release (e.g. `v1.0.0`) and the
packages are added automatically; downloading and installing with
`sudo apt install ./system-watch_*.deb` or `sudo dnf install ./system-watch-*.rpm`.

## License
MIT. See [LICENSE](LICENSE).
