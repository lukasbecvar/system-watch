# System Watch
A terminal system monitor and interactive process manager for Linux, written
from scratch in C++20 with ncursesw. It reads metrics directly from `/proc` and
`/sys`, draws a live dashboard, and lets you search, sort, inspect, and kill
processes without leaving the terminal.

## Preview
![preview](.github/assets/preview.png)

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
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSYSTEM_WATCH_WERROR=ON
cmake --build build
```

## Run
```sh
./start.sh               # build if needed, then run
./start.sh --no-gpu      # arguments are passed to system-watch
./build/system-watch     # run an existing build directly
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
| Mouse click | Show details of the clicked process; click again to close |
| Mouse wheel | Scroll the process list |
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
While the mouse is captured, hold Shift to select text in most terminals.

Inside the settings overlay, Up/Down selects a row, Enter/Space toggles it,
and Left/Right changes the refresh interval. `s` saves the current settings to
the active configuration file, and Esc closes the overlay. Settings apply
immediately for the running session.
SIGKILL is irreversible, so the application always asks for confirmation. It
refuses to kill PID 1 and itself. Killing other processes still depends on the
usual Linux permission rules (normally root or the process owner).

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
Ready-made files for x86_64 and ARM64 are attached to every
[release](https://github.com/lukasbecvar/system-watch/releases/latest). The
commands below install version 1.2.1; change `VERSION` to install another one.
All variants provide `sysw` as a short alias for `system-watch`.
### Debian / Ubuntu
Requires Ubuntu 24.04, Debian 13, or newer.
```sh
VERSION=1.2.1
ARCH=$(dpkg --print-architecture)   # amd64 or arm64
wget "https://github.com/lukasbecvar/system-watch/releases/download/${VERSION}/system-watch_${VERSION}_${ARCH}.deb"
sudo apt install "./system-watch_${VERSION}_${ARCH}.deb"
```
To uninstall, run `sudo apt remove system-watch`.
### Fedora
Packages are built on the latest Fedora release.
```sh
VERSION=1.2.1
ARCH=$(uname -m)   # x86_64 or aarch64
sudo dnf install "https://github.com/lukasbecvar/system-watch/releases/download/${VERSION}/system-watch-${VERSION}-1.${ARCH}.rpm"
```
To uninstall, run `sudo dnf remove system-watch`.
### From source
[Build](#build) the project first, then run:
```sh
sudo cmake --install build
```
By default this installs the executable to `/usr/local/bin`, the example
configuration to `/usr/local/share/system-watch/default.toml`, and the manual
page to `/usr/local/share/man/man1/system-watch.1`. Override the prefix with
`-DCMAKE_INSTALL_PREFIX=...` at configure time.
### Manual binary installation
The standalone binary works on other distributions with glibc 2.38 or newer and
ncurses 6. It does not include the manual page or the example configuration.
```sh
ARCH=x86_64   # or arm64
wget "https://github.com/lukasbecvar/system-watch/releases/latest/download/system-watch-linux-${ARCH}"
sudo install -m 755 "system-watch-linux-${ARCH}" /usr/local/bin/system-watch
sudo ln -sf system-watch /usr/local/bin/sysw
```
To uninstall, run `sudo rm /usr/local/bin/system-watch /usr/local/bin/sysw`.

## Packaging
CPack is configured, so you can build distributable packages locally:
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cpack --config build/CPackConfig.cmake -B build/packages -G DEB   # Debian/Ubuntu
cpack --config build/CPackConfig.cmake -B build/packages -G RPM   # Fedora/RHEL (needs rpmbuild)
```
A helper script wraps those steps, no release required:
```sh
./package.sh                 # DEB + RPM into ./dist
./package.sh -p DEB          # only Debian package
./package.sh -p RPM          # only RPM package (needs rpmbuild)
./package.sh --version 1.2.3 # override the package version
./package.sh --no-tests      # skip the test suite
```
The `.github/workflows/tests.yml` workflow builds with warnings as errors and
runs the test suite on x86_64 and ARM64 on every push and pull request.
Three GitHub Actions workflows run on `release` (type `created`), build with
warnings as errors, run the test suite, and attach files for x86_64 and ARM64
to the release (`softprops/action-gh-release`). Create a release (e.g.
`v1.0.0`) and the files are added automatically:
- `.github/workflows/distribute-release-debian.yml` — Ubuntu 24.04 builds a `.deb`
  (`dpkg-deb`, no `rpmbuild` needed).
- `.github/workflows/distribute-release-fedora.yml` — Fedora container builds a
  native `.rpm` (`rpm-build`; `ncurses-devel`), avoiding an Ubuntu-built RPM.
- `.github/workflows/distribute-release-binary.yml` — plain executables
  `system-watch-linux-x86_64` and `system-watch-linux-arm64`.

## License
This software is licensed under the [MIT license](LICENSE).
