# (A)droid Bootloader — fastbootd port notes

Fork of `raspberrypi/rpi-fastbootd` (AOSP 14 `system/core/fastboot` extracted
to standalone CMake). This document tracks the RPi → Apple Silicon port.

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
# Output: build/fastboot/fastbootd
```

Verified on Ubuntu 24.04 arm64 (see `../adroid-lima.yaml` for the build VM):
`fastbootd -i tcp` listens on :5554 and answers `fastboot getvar all`.

Port fix applied upstream of any deps work: `device/usb.h` now `#undef`s
`UNUSED` after `<liburing.h>` — Debian's liburing defines it as a macro that
collides with the `UNUSED()` template in android-base `macros.h`.

`MAC_RPI_STUBS` defaults **ON** in this fork (pass `-DMAC_RPI_STUBS=OFF` to
build the RPi product). It replaces three RPi-only libraries with backends
in `port/stubs/` (real headers kept in `port/rpi-headers/` for reference):

| Library | Backend | Real backend (future) |
|---|---|---|
| `librpifwcrypto` (key provision/HMAC/ECDSA sign) | stub: all ops → `NOT_SUPPORTED` | none on Apple Silicon; candidates: software keystore, SEP via driver, or skip secure-boot features |
| `libblockdeviceid` (`bdi_get_id`) | **working** sysfs impl (`block_device_id_stub.c`) — reads NVMe `serial`/MMC `cid`; Apple NVMe exposes a serial like any other | done — could still swap for the real crate, identical ABI |
| `librpi-verity-sign` | stub: `ERR_OTP_UNSET` | needs a signing key first |

Non-optional external deps (install on the target):
`android-libbase-dev android-libcutils-dev liburing-dev libsystemd-dev
libfdisk-dev zlib1g-dev libssl-dev libjsoncpp-dev`

## Per-file disposition

### `fastboot/device/` — the daemon

| File | Disposition |
|---|---|
| `main.cpp` | DONE — `LockOtpKeyAtStartup` block removed (both call sites) |
| `fastboot_device.cpp/h` | KEEP — command loop; `session_policy.h` is generic |
| `commands.cpp` | DONE — RPi `oem` handlers deleted (`fwcrypto`, `eeprom-update/verify/read`, `mac`, `otp`) + dispatch arms; 25 RPi getvar registrations + `mmc-extcsd` special var removed. Kept generic machinery: `crypt*`, `part*`, `mount/umount`, `download/upload-file`, `gpioset`, `verity*`, `idp*`, `bmap-*`, `led`, `flash-pipeline/flash-commit`. Mac commands ADDED: `oem adt [path]` (browse/dump `/proc/device-tree`, the kernel's translated ADT), `oem nvme` (NVMe controllers + namespaces via sysfs), `oem unsafe-allow-gpt` (session unlock). GPT guard: `partinit`/`partapp` refuse to rewrite a GPT containing foreign-OS type GUIDs (APFS/CoreStorage/Apple Boot/HFS+/ESP/Windows) until unlocked — windows-on-m1 coexistence, see `../WINDOWS-ON-M1.md` |
| `variables.cpp` | DONE — dead RPi handler bodies + OTP/nvmem/revision-code helpers deleted (~450 lines); `GetSecure` now returns device lock status, `GetBootloaderBuildTimestamp` returns "not available", MAC getvars are DT-only (`GetMacFromDeviceTree`). Matching decls pruned in `variables.h`. `GetProduct`/`GetSerial` already read generic DT paths (`devicetree/base/model`, `serial-number`). Mac getvars ADDED: `chip-id` + `board-id` parsed from `/proc/device-tree/compatible` (`apple,t*`/`apple,j*`) |
| `flashing.cpp` | ADAPT — uses `rpiparted` (generic GPT/libfdisk — KEEP for now). For real Android `super` dynamic partitions, wire AOSP liblp instead |
| `utility.cpp/h` | ADAPT — `RpiFwCrypto` wrapper now hits the stub; swap `GetDeviceSerialNumber`/device-id sources for ADT values |
| `usb.cpp/h`, `usb_client.cpp/h`, `usb_iouring.cpp/h`, `tcp_client.cpp/h` | KEEP — FunctionFS + io_uring + TCP transports, all generic Linux |
| `crypto_native.cpp/h` | OPTIONAL — libcryptsetup LUKS2 is generic Linux, keep if FDE wanted |
| `eeprom.cpp/h` | DEAD — no production callers left after variables.cpp trim; still compiled (otp_test.cpp refs). Remove from SOURCES when tests are dropped |
| `otp.cpp/h` | DEAD — same status as eeprom; Mac analog is SEP/nvram (read-only at best) |
| `partition_lock_manager.*`, `flash_pipeline.*`, `file_write.*`, `session_policy.h` | KEEP — generic |
| `test/` | KEEP — needs `third_party/Catch2` submodule (`git submodule update --init`) |

### `fastboot/` — shared protocol/transports

`socket.cpp`, `tcp.cpp`, `udp.cpp`, `transport.h`, `constants.h` — KEEP.
Host-tool files (`fastboot.cpp`, `fastboot_driver.cpp`, `usb_osx.cpp` …)
are the *client*; not built by this tree but useful reference.

### Vendored libs

| Dir | Disposition |
|---|---|
| `libsparse/` | KEEP — Android sparse image (un)packing, required for `flash` |
| `libasyncio/` | KEEP — AOSP asyncio for FunctionFS sockets |
| `rpiparted/` | KEEP for now — GPT partition ops via libfdisk, hardware-agnostic |
| `rpiidp/` | OPTIONAL — JSON image-description provisioning; replace with ADT/GPT layout or drop |
| `third_party/rpi-verity-verifier/` | unused under MAC_RPI_STUBS |

## Runtime

- configfs gadget: `fastboot/systemd/bin/{initialise_configfs,fastboot_udc_attach}`
  create `ffs.fastboot` and bind it to the UDC. Already generalized:
  `fastboot_udc_attach` binds the first UDC it finds (works with Apple
  `dwc3`), the module list loads `dwc3` (was `dwc2`), manufacturer string
  is `Apple`, serial falls back to generic `/proc/device-tree/serial-number`,
  and install paths moved to `/usr/lib/adroid-fastbootd/bin`.
- The daemon opens `/dev/usb-ffs/fastboot/{ep0,ep1,ep2}` (`device/usb_client.cpp`).
- TCP mode needs no USB: `fastbootd` listens; host uses
  `fastboot -s tcp:<mac-ip>:5554`.

## First milestone

Daemon answering `fastboot getvar all`, `fastboot reboot`, `fastboot flash`
to a GPT partition on the internal NVMe over TCP — no USB gadget needed.
