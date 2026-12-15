# YASDI SDK for SMA inverters

YASDI (Yet Another SMA Data Implementation) is SMA's legacy C SDK for
communicating with devices using SMANet and SunnyNet. This repository is based
on [konstantinblaesi/yasdi](https://github.com/konstantinblaesi/yasdi), a mirror
of the original SMA SDK. It preserves the original libraries and mini shell
while improving modern compiler, 64-bit, macOS and POSIX compatibility.
It is not an official SMA release. Protocol support depends on the device and
its communication interface; this is not a general Speedwire or Modbus client.

## Quick start

1. Install the build tools for your platform (see below).
2. From the repository root, configure, build and test:

   ```sh
   cmake -S sdk/projects/generic-cmake -B build \
     -DCMAKE_BUILD_TYPE=Release -DYASDI_UNITTEST=ON
   cmake --build build --parallel
   ctest --test-dir build --output-on-failure
   ```

3. Create a configuration file for your own adapter, following
   [Configuration and usage](docs/usage.md).
4. Run `./build/yasdishell /absolute/path/to/yasdi.ini` on POSIX, or
   `./build/yasdishell.exe` with the configuration path on Windows.
   See the library-search instructions below if a module cannot be loaded.

The above test command targets POSIX; use the Windows build instructions below
for the MinGW build-only configuration.

## Build prerequisites

CMake **3.20 or newer**, a C11-capable compiler, and a build tool such as Make
or Ninja. Python 3 is needed for the POSIX serial integration tests, not for
building or running the SDK itself.

### macOS (Intel and Apple Silicon)

Install Apple's command-line tools if they are not already installed:

```sh
xcode-select --install
```

Using [MacPorts](https://www.macports.org/), install the dependencies:

```sh
sudo port install cmake python313
export PATH="/opt/local/bin:/opt/local/sbin:$PATH"
cmake --version
clang --version
/opt/local/bin/python3.13 --version
```

If you do not want the optional tests, only CMake is required from MacPorts.
Use your installed MacPorts Python version if different. Build natively for
both architectures using the same commands; do not mix Intel and ARM64
libraries in one build directory. To select the Python interpreter explicitly:

```sh
cmake -S sdk/projects/generic-cmake -B build \
  -DCMAKE_BUILD_TYPE=Release -DYASDI_UNITTEST=ON \
  -DPython3_EXECUTABLE=/opt/local/bin/python3.13
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Homebrew is not required. The initial macOS changes were tested with an
actual serial-connected inverter on macOS 15.8.3; subsequent portability
changes need the CI and physical-device retest described below.

### Debian / Ubuntu

```sh
sudo apt update
sudo apt install build-essential cmake python3
```

Use the quick-start commands above. To use Clang, install `clang` and set
`CC=clang` before the first CMake configure in a new build directory.

### Alpine Linux (musl)

```sh
apk add --no-cache build-base cmake python3
cmake -S sdk/projects/generic-cmake -B build \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-DLIBC_MUSL \
  -DYASDI_UNITTEST=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Windows (MinGW-w64 / MSYS2)

Use the MSYS2 UCRT64 terminal, not the MSYS or Visual Studio shell:

```sh
pacman -Syu
# Restart the terminal if instructed, then update again.
pacman -S --needed mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake -S sdk/projects/generic-cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
cmake --install build --prefix "$PWD/install"
```

The Windows target is MinGW-w64, not MSVC. The current POSIX tests do not
exercise Windows; the CI Windows job verifies compilation and installation.
Use the Windows example configuration and the appropriate COM port. Native
Windows runtime and physical-device compatibility are not yet established.

## Build options

| CMake option | Default | Description |
| --- | --- | --- |
| `YASDI_DRIVER_SERIAL` | `ON` | Build serial driver module |
| `YASDI_DRIVER_IP` | `ON` | Build UDP driver module |
| `YASDI_UNITTEST` | `OFF` | Enable hardware-independent POSIX tests |
| `YASDI_DEBUG_OUTPUT` | `OFF` | Compile verbose diagnostic output |
| `CMAKE_BUILD_TYPE` | Generator default | Use `Release` or `Debug` explicitly |
| `CMAKE_INSTALL_PREFIX` | Platform default | Install location |

The optional legacy Bluetooth, TCP and C++ modules are not included in this
source distribution. Do not enable them. Use separate build directories for
compiler, architecture or sanitizer changes. Generated `project.h` and
`version.h` live in the build tree; do not edit the checked-in fallback headers
for CMake builds.

For debug output:

```sh
cmake -S sdk/projects/generic-cmake -B build-debug \
  -DCMAKE_BUILD_TYPE=Debug -DYASDI_DEBUG_OUTPUT=ON -DYASDI_UNITTEST=ON
cmake --build build-debug --parallel
ctest --test-dir build-debug --output-on-failure
```

## Installation and shared libraries

Install into a user-owned prefix without elevated privileges:

```sh
cmake --install build --prefix "$HOME/.local"
"$HOME/.local/bin/yasdishell" "$HOME/.config/yasdi/yasdi.ini"
```

On POSIX the executable and shared libraries use relative install search paths.
When running directly from a build tree, use an explicit library path if
needed (especially for modules loaded dynamically):

```sh
# Linux / other ELF systems
LD_LIBRARY_PATH="$PWD/build${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  ./build/yasdishell /absolute/path/to/yasdi.ini
# macOS
DYLD_LIBRARY_PATH="$PWD/build${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}" \
  ./build/yasdishell /absolute/path/to/yasdi.ini
```

On Windows the DLLs and executable are installed in the same `bin` directory;
use the MSYS2 UCRT64 terminal for the compiler runtime DLLs. For application
integration, see the public headers in `sdk/libs/` and `sdk/samples/`.

## Usage and troubleshooting

See [the full usage guide](docs/usage.md) for serial and UDP configurations,
channel lists, interactive commands, debug output and troubleshooting.
Only communicate with equipment you own or are authorized to service. Read
status before changing parameters; never use the SDK to defeat protections or
force operation despite an unresolved safety fault.

## Containers

Build from the repository root with Docker or Podman:

```sh
docker build -t yasdi -f container/debian.Containerfile .
# Or use container/alpine.Containerfile
```

On a Linux host with a serial adapter, mount a configuration directory with a
writable channel-list cache and pass only the required device:

```sh
docker run --rm -it --device=/dev/ttyUSB0 \
  -v "$PWD/config:/config" yasdi yasdishell /config/yasdi.ini
```

For rootless Podman use equivalent options and appropriate host permissions.
On macOS/Windows, USB-serial passthrough to the container VM is not automatic;
prefer the native build for serial communication.

Release workflows publish multi-architecture images to the repository's own
GHCR namespace (`ghcr.io/<owner>/<repository>`), with `debian-latest`,
`alpine-latest` and distro-specific release tags. No custom registry credentials
are needed if the repository's Actions token has package write permission.

## Validation and contribution

Run `ctest --test-dir build --output-on-failure` before submitting changes.
The tests use temporary files and pseudo-terminals rather than physical
inverters. They cover core alignment and byte conversion, queues, scheduler
lifecycle, repeated initialization/reset/shutdown, serial I/O and error paths,
and simulated unplug/replug using local pseudo-terminals.
They do not prove complete device protocol or electrical compatibility.

The CI workflow targets Linux x86-64/ARM64, macOS Intel/ARM64, Linux musl and
MinGW-w64, including a Linux ASan/UBSan job. A workflow entry is not evidence of
successful execution: check the Actions results for the current commit.
FreeBSD and other historical platforms remain experimental/unverified.

The original SMA documentation is in [docs](docs) and [sdk/README](sdk/README).
The source is distributed under its original [license](sdk/LICENSE); see
[sdk/COPYRIGHT](sdk/COPYRIGHT) and the file headers for attribution.
