# Configuration and usage

## Choose the physical interface

YASDI supports legacy SMA serial and UDP communication. Check the manual for
the exact device and adapter. RS232 and RS485 are different electrical
interfaces; the `Media` setting is not a converter. Do not connect a logic-level
UART to RS232/RS485 without the correct interface. Follow manufacturer safety
instructions for grid-connected and photovoltaic equipment.

### Locate a serial adapter

On macOS, list the callout devices before and after plugging in the adapter:

```sh
ls /dev/cu.*
```

Use the corresponding `/dev/cu.*` name, typically starting with `cu.usbserial`
or `cu.wchusbserial`. Install the adapter manufacturer's macOS driver only if
required. On Linux, check `/dev/serial/by-id/`, `/dev/ttyUSB*` or `/dev/ttyACM*`;
prefer the stable by-id path where available. On Debian/Ubuntu the serial device
is commonly owned by `dialout`; if needed, add your account to the correct group
and log out and back in. Avoid running the shell as root or making device nodes
world-writable. On Windows, find the assigned COM port in Device Manager.

### Minimal serial configuration

Start from [the POSIX example](../sdk/projects/generic-cmake/yasdi-posix.ini)
or [the Windows example](../sdk/projects/generic-cmake/yasdi-windows.ini), or
save the following as `yasdi.ini` in a user-writable directory, for example
`$HOME/.config/yasdi/` (create the directory first).

```ini
[DriverModules]
Driver0=yasdi_drv_serial

[COM1]
Device=/dev/cu.usbserial-EXAMPLE
Media=RS232
Baudrate=1200
Protocol=SMANet
TraceBytes=0

[Misc]
#DebugOutput=stderr
```

Replace `Device` with your actual device path (`/dev/ttyUSB0` on Linux, `COM1`
on Windows, for example). Select the correct media, baud rate and protocol for
your hardware. 1200 baud is an example, not a universal setting. For RS485, use
`Media=RS485` and the appropriate adapter; for supported legacy powerline
installations use the settings documented for the corresponding hardware.
Legacy powerline devices may require `Media=Powerline` and
`Protocol=SunnyNet`; this combination has not been validated by these tests.
Enable only the driver modules and interfaces you intend to use. Number driver
entries consecutively starting at `Driver0`.

### UDP configuration

For an authorized compatible SMA UDP device on a trusted local network:

```ini
[DriverModules]
Driver0=yasdi_drv_ip

[IP1]
Protocol=SMANet
Device0=192.0.2.10

[Misc]
#DebugOutput=stderr
```

`192.0.2.10` is a documentation address; replace it with the address of your
own compatible device. The legacy master UDP port is 24273, with device port
24272 by default. Do not expose these interfaces to the public Internet.
UDP compatibility with real hardware is not established by the current tests.

### Channel-list cache

The SDK downloads and caches device channel definitions under `devices/` beside
the INI file by default. That location must be writable. You can override it
with `Misc.ChannelListDir` using a dedicated absolute path. Keep a backup of
any vendor-provided definitions; stale or mismatched channel definitions may
cause incorrect decoding. Do not copy caches between different device types
or firmware versions without confirming their compatibility. Keep private
configurations, channel caches and logs outside the source tree.

## Run the mini shell

Use the build/install commands in [README](../README.md). With no argument the
shell uses `yasdi.ini` in the current directory. Prefer an explicit absolute
path when troubleshooting.

```sh
./build/yasdishell "$HOME/.config/yasdi/yasdi.ini"
```

The shell starts the configured drivers; at least one must open successfully.
At the `Command ('?' for help):` prompt, use the following commands:

| Command | Purpose |
| --- | --- |
| `?` | Display help |
| `e` | Synchronous device detection |
| `b` | Asynchronous device detection |
| `z` | Stop asynchronous detection |
| `d` | List discovered devices and handles |
| `a` | Read current spot channels |
| `p` | Read parameter channels |
| `t` | Read diagnostic/test channels visible at the current access level |
| `l` | Change access level using authorized credentials |
| `s` | Set a parameter (service operation; not needed for monitoring) |
| `m` | Remove a device from the local list |
| `q` | Exit (EOF also exits) |

For normal monitoring, start detection with `b`, enter the expected device count,
wait for detection to finish, list devices with `d`, and use `a` with the handle
reported for your device. `p` and `t` are additional reads. Handles are session
specific and must not be hard-coded across different discoveries. Detection
performs legacy bus address configuration, so it is not entirely passive.

Parameter values and channel availability depend on the device, firmware and
access level. Never guess channel handles or enum values. Parameter writes
should only be carried out by an authorized technician following the applicable
SMA service documentation. In particular, acknowledging a fault does not repair
a defective component or establish electrical safety.

## Debugging

Build with `-DYASDI_DEBUG_OUTPUT=ON` and enable `DebugOutput=stderr` (or a writable
log filename) in `[Misc]` to see library diagnostics. `TraceBytes=1` in a POSIX
serial section enables raw TX/RX logging, even for diagnosing partial transfers.
Disable it during normal operation. Logs can contain identifying serial numbers,
measurements and parameter data; redact them before posting publicly.

Capture output on POSIX:

```sh
./build-debug/yasdishell /absolute/path/to/yasdi.ini 2>&1 | tee yasdi-run.log
```

If using build-tree libraries, set the platform-specific library search path as
shown in the README. Keep logs outside version control.

| Symptom | Check |
| --- | --- |
| Initialization fails | INI path, driver module names, enabled build targets, library search paths |
| No drivers online | Correct adapter path, permissions, baud rate, another process using the port |
| No device detected | Correct physical interface, adapter driver, power state, protocol and expected device count |
| Some channels not listed | Device firmware, access level and channel-list cache |
| Serial device unplugged | POSIX retries a lost connection at a limited rate; stable device path is important |
| Discovery timeout | Some broadcast requests time out normally; look for actual device responses and final discovery status |
| No debug messages | Build-time `YASDI_DEBUG_OUTPUT` plus runtime `DebugOutput` |

An initially unavailable port is reported as an open failure; automatic
reconnection applies to a previously opened POSIX port after a detected loss.
A replacement adapter may have a different device name. Frames are not replayed
automatically after a failed write; re-read state before any further operation.

## Using the library in applications

The `yasdi` library provides the protocol/driver core and `yasdimaster` the
master API. Start with the original headers in `sdk/libs/`, the examples under
`sdk/samples/` and the SDK manual. Initialize, select the intended driver,
perform discovery and reads, take drivers offline, then shut down the library.
Use a single owner for lifecycle calls; the regression tests do not establish
that simultaneous API calls, callbacks and shutdown from arbitrary threads
are safe. `Misc.NoThread` is an advanced embedding setting, not a recommended
interactive shell configuration.
