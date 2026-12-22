# (A)droid Bootloader

Bare-metal fastboot for Apple Silicon Macs. The Mac is the *device*; a host
machine runs the standard `fastboot` client (platform-tools, any OS). No
Linux or limine layer between m1n1 and the Android kernel — u-boot is the
entire firmware surface.

## Stack

**Bare-metal rule**: nothing between m1n1 and the Android kernel runs
Linux or limine. The bootloader/fastboot layer is u-boot only; the first
Linux anything is the Android kernel u-boot hands control to.

```
aura stage1 (m1n1-based, chainload)
   └─> u-boot stage2 (bare metal)
        ├─ `fastboot` command ──►  fastboot (the whole flashing surface)
        │     transport: USB gadget (needs dwc3+ATC port)
        │                or TCP/UDP (works today w/ net dev)
        │   "recovery mode" == this same u-boot back in fastboot mode
        └─ booti ──► Android kernel Image + dtb + ramdisk (ESP or GPT)
```

Consequences of dropping the Linux fastbootd-in-initramfs plan:

- `adroid-fastbootd` is repositioned: protocol testbed + feature
  reference (TCP-verified), not the production daemon.
- Every fastbootd-equivalent feature the design needs must be ported
  into u-boot C — see "Bare-metal fastbootd duties" below.
- No userspace stage exists, so there is no `is-userspace` / logical-
  partition engine: `super` flashes as a single raw image (static
  lpmake layout, host-side). Details below.
- TWRP/Linux recovery GUIs are outside this project's scope; the EvoX
  device tree can ship whatever recovery it wants on top.

## Components

| Path | What | Source |
|---|---|---|
| `sources/u-boot/` | Bootloader-stage fastboot (sparse checkout) | aurora-silicon/u-boot `main` |
| `sources/m1n1/` | DWC3 device-mode + Apple Type-C (ATC) bring-up reference | aurora-silicon/m1n1 `main` |
| `sources/aosp-system-core/` | Canonical AOSP fastboot/fastbootd tree (sparse: `fastboot/`) | aosp-mirror |
| `sources/rpi-fastbootd/` | Reference: AOSP fastbootd extracted to standalone CMake | raspberrypi |
| `sources/fastbootd-rs/` | Minimal Rust fastbootd (protocol skeleton) | Maccraft123 |
| `sources/windows-on-m1/` | Native-Windows-on-J313 project (install/boot contracts) | paulsmir |
| `sources/linux/` | Kernel source — reference browse copy only (case-truncated checkout, see below) | aurora-silicon `main` + `evox-pinned` @ cafee219 |
| `sources/evox-kernel-apple-m1/` | Android kernel delta: config fragment, golden config, build scripts | dracinn |
| `sources/evox-apple-silicon/` | EvoX distribution: signed channel catalogs + OS payload releases | dracinn |
| `adroid-fastbootd/` | Protocol testbed + feature reference — rpi-fastbootd fork, RPi stubs (production surface is u-boot, bare-metal) | this project |
| `adroid-uboot/` | fastboot config fragment + dwc3-apple porting notes | this project |

Coexistence with `paulsmir/windows-on-m1` (install paths, USB proxy
contract, GPT safety, boot.bin packaging): see `WINDOWS-ON-M1.md`.
t8103 register/protocol facts mined from that repo for this port
(ANS/NVMMU, RTKit, PMGR, DWC3+DART, SMC, AIC): `APPLE-HW-NOTES.md`.

## fastboot (bootloader stage) — u-boot

Code already in `sources/u-boot/`:

- `cmd/fastboot.c` — `fastboot <usbdev>` / `fastboot udp` / `fastboot tcp`
- `drivers/fastboot/fb_command.c` — command table (getvar, download, flash,
  erase, boot, continue, reboot{,-bootloader,-fastboot,-recovery}, set_active, oem *)
- `drivers/fastboot/fb_block.c` — block-device flash backend → Apple NVMe
  (`CONFIG_NVME_APPLE=y`, use `FASTBOOT_FLASH` + `BLK`, not fb_mmc)
- `drivers/usb/gadget/f_fastboot.c` — USB gadget function
- `net/fastboot_tcp.c`, `net/fastboot_udp.c` — IP transports

### Config delta vs `apple_m1_defconfig`

```kconfig
CONFIG_FASTBOOT=y
CONFIG_FASTBOOT_BUF_ADDR=<safe RAM region>   # see dts/loader addresses
CONFIG_FASTBOOT_BUF_SIZE=0x40000000          # e.g. 1 GiB, must fit super.img
CONFIG_FASTBOOT_FLASH=y
# Fastest path (no new drivers): fastboot over TCP via USB-Ethernet dongle
CONFIG_NO_NET=n
CONFIG_TCP_FUNCTION_FASTBOOT=y
# USB gadget path (needs dwc3 device-mode + ATC phy bring-up, see below)
CONFIG_USB_GADGET=y
CONFIG_USB_GADGET_DOWNLOAD=y
CONFIG_USB_FUNCTION_FASTBOOT=y
CONFIG_USB_GADGET_VENDOR_NUM=0x18d1          # must be a VID the fastboot client accepts (0x18d1=Google, 0x05ac won't be picked up)
CONFIG_USB_GADGET_PRODUCT_NUM=<pid>
CONFIG_USB_GADGET_MANUFACTURER="(A)droid"
```

## Bare-metal fastbootd duties — what must live in u-boot

With the Linux fastbootd layer dropped, the fastbootd-only surfaces
move into u-boot (`drivers/fastboot/`). What u-boot already provides:
the full command table (getvar, download, flash, erase, boot, continue,
reboot{,-bootloader,-fastboot,-recovery}, set_active, oem), `has-slot` /
`current-slot` probing, `is-userspace` (always "no" — correct here), and
GPT write with header validation (`fb_mmc.c` `is_valid_gpt_buf` +
`write_mbr_and_gpt_partitions` — must be ported to `fb_block` for ANS).

To port from `adroid-fastbootd` (the reference impl) into u-boot:

- **Apple getvars** (`chip-id`, `board-id`, product/platform): add to
  `fb_getvar.c` dispatch; source from ADT/`/chosen` + SoC fuse regs.
- **`oem adt` / `oem nvme`**: u-boot already dispatches `oem *` —
  register handlers (`fb_command.c`).
- **GPT protection** (`partinit`/`partapp` protected-GUID refusal +
  `oem unsafe-allow-gpt` session arm): port into the u-boot GPT-write
  and `flash` paths so writes refuse Apple/macOS/Windows type GUIDs
  unless armed. Same semantics, new home — see `adroid-fastbootd/` for
  the GUID list.
- **Dynamic `super` partitions**: no liblp in u-boot and no userspace
  stage — strategy is a *static* lp layout produced host-side
  (`lpmake` in evox-build-infra, pinned in the manifest) and flashed as
  one raw `super` image. `update-super`, `create-logical-partition`,
  `resize-partition`, `snapshot-update` are **unsupported**; document
  that in getvar/oem responses. This is fine for a fixed-layout ROM —
  it only rules out device-side repartitioning.
- **Slots**: single-slot; `has-slot`/`current-slot` already answer.
- **Kernel launch**: u-boot `booti` loads Android `Image` + injected
  j313 DTB + ramdisk from ESP or a GPT partition — no limine, no
  second bootloader.

## fastbootd reference daemon — adroid-fastbootd

Fork of raspberrypi/rpi-fastbootd (itself AOSP 14 `system/core/fastboot`
extracted to plain CMake — no Soong, no binder/HAL). RPi-only hardware
deps are stubbed behind `-DMAC_RPI_STUBS=ON`; see `adroid-fastbootd/port/MACPORT.md`
for the per-file keep/adapt/drop table.

**Role**: protocol testbed + feature reference for the surfaces listed
above (its Apple getvar/oem/GPT-protection implementations are the spec
the u-boot ports are written against). Still useful for exercising a
real `fastboot` client over TCP from the Lima VM.

Build deps (target: Debian-family arm64 Linux on the Mac):
`android-libbase-dev android-libcutils-dev liburing-dev libsystemd-dev
libfdisk-dev zlib1g-dev libssl-dev libjsoncpp-dev` (+ optional libcryptsetup,
libgpiod, flashrom).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release adroid-fastbootd
cmake --build build -j
```

(`MAC_RPI_STUBS` defaults ON in the fork; `-DMAC_RPI_STUBS=OFF` rebuilds the
RPi product.)

**Verified**: builds and runs on Ubuntu 24.04 arm64 — daemon answers a real
`fastboot -s tcp:<ip>:5554 getvar all` (version-fastbootd 14.0.0,
cpu-abi arm64-v8a); RPi-only vars report `not available`/`error` via stubs.

## Kernel — aurora-silicon/linux + evox delta

`sources/evox-kernel-apple-m1/` is a delta-only repo (dracinn): Android
Kconfig fragment, golden config, build/audit scripts. Source is
`aurora-silicon/linux` pinned to `kernel.pin` (currently `cafee219`).

Build recipe (`sources/evox-kernel-apple-m1/scripts/build-kernel.sh`):
`aurora_defconfig` → merge `configs/apple_m1.fragment` → `olddefconfig` →
`make ARCH=arm64 LLVM=1 Image dtbs modules`. LLVM toolchain is mandatory —
fragment enables kCFI (`CONFIG_CFI`) + `CONFIG_SHADOW_CALL_STACK`.

**Case sensitivity**: the workspace volume is case-insensitive APFS, so
`sources/linux/` is a browse/reference copy only — git dropped the
colliding netfilter files at checkout (`xt_dscp.c`/`xt_DSCP.c`,
`ipt_ECN.h`/`ipt_ecn.h`, …). Build checkouts and `OUT=` must live on a
case-sensitive FS; in the Lima VM use guest-local ext4.

In-VM layout used:

```sh
# one-time: pinned, case-clean source checkout on guest ext4
git -C /adroid/sources/linux fetch --depth 1 origin <kernel.pin sha>
git -C /adroid/sources/linux branch -f evox-pinned FETCH_HEAD
git clone --depth 1 -b evox-pinned file:///adroid/sources/linux ~/linux

# build (deps: clang lld llvm + the VM's existing kernel deps)
cd /adroid/sources/evox-kernel-apple-m1
UPSTREAM=$HOME/linux OUT=$HOME/evox-build ./scripts/build-kernel.sh
./scripts/audit-kernel-config.sh ~/evox-build/.config
```

Artifacts: `~/evox-build/arch/arm64/boot/Image`, `~/evox-build/dtbs/`.
Deploy per `sources/evox-kernel-apple-m1/boot/INSTALL.md`: `Image` → ESP,
plus the **injected** j313 DTB (carries `firmware/android/fstab` nodes —
do NOT replace it with a raw build DTB).

**Verified build** (adroid VM, clang 18.1.3): `build/Image` = Linux
7.3.0+, ~75 MB; `build/config`; `build/dtbs/t8103-j313.dtb`.
Audit (`scripts/audit-kernel-config.sh`): **0 mismatches** — all
first-stage requirements satisfied (`NVME_APPLE`, `DRM_APPLE`, `EROFS`,
`DM_VERITY`, `BLK_DEV_LOOP`, binder, `USB_DWC3_APPLE`, `NTFS3`,
`CFI`+`SCS` all `=y`).

fastbootd crossover: the fragment now also forces the gadget stack
built-in — `USB_GADGET=y`, `USB_LIBCOMPOSITE=y`, `USB_F_FS=y`,
`USB_CONFIGFS=y`, `USB_DWC3_DUAL_ROLE=y` (aurora_defconfig's `USB_GADGET=m`
previously capped `USB_CONFIGFS` at `=m` and dropped the DWC3 choice to
host-only). This kernel can run the `adroid-fastbootd` configfs
FunctionFS path natively — the same path adb uses. Remaining unknown is
purely hardware: `dwc3-apple` device role + ATC PHY ordering on real
silicon, same risk area as the u-boot glue.

## Distribution — evox-apple-silicon

`sources/evox-apple-silicon/` is the EvoX user-facing distribution repo
(channels, catalogs, installer docs — no code). It defines the payload
contract this stack ultimately serves:

- `channels/<channel>/catalog.signed.json` — outer JSON
  `{catalog: base64(JSON), schema_version: 1, signature: base64}`;
  inner catalog `schemaVersion: 5` with a `models[]` list.
- Per-model entry: `deviceIdentifier` (`apple,j313` style), `status`,
  pinned `asahiInstaller{Tag,Revision,DataRevision}` (upstream Asahi
  installer pin the installer fork builds on), `metadataDigest` /
  `payloadDigest` (`sha256:`), `metadataArtifact` (`installer_data.json`)
  and `payloadArtifact` (the OS package zip, ~200 MB), plus
  `installationProfile: "evolutionx-android"`.
- Installer: EvoX fork of the aurora/Asahi installer — i.e. the m1n1 →
  u-boot chain this project builds is the expected stage-2 path.
- Current state (Dec 2026): skeleton — all 65 `apple,j*` models are
  listed `enabled` but point at one template j313 payload
  (`v0.1.0-evox-j313` release, not yet published; identical digests are
  placeholders). First real release waits on `evox-m1-manifest/pins/`.

Relevance here: the payload zip is what fastboot/fastbootd will flash, so
`getvar`/`oem` surfaces should answer in the catalog's vocabulary —
`deviceIdentifier` (`apple,j313`) should line up with fastbootd's
`chip-id`/`board-id`/ADT reporting, and dynamic-partition/slot handling
in the daemon must match whatever layout `installer_data.json` declares
(schema still unsettled until a real release exists).

Sibling repos in the same program: `dracinn/evox-m1-manifest` (repo
manifest + release pins), `dracinn/evox-device-apple-m1` (Android device
tree for j313), `dracinn/evox-m1-status` (project internals/status hub).
Interface contracts nominally live in `apple-silicon-multios/interfaces/`
per STATE.md.

## Build VM

`adroid-lima.yaml` — Lima (Virtualization.framework, native arm64) Ubuntu
24.04 guest, workspace mounted at `/adroid`, all build deps provisioned:

```sh
brew install lima
limactl start --name=adroid ./adroid-lima.yaml
limactl shell adroid      # then: cd /adroid/adroid-fastbootd && cmake --build build -j
```

macOS-side edits in the workspace show up instantly in the guest.

Runtime needs kernel: `CONFIG_USB_CONFIGFS`, `CONFIG_USB_F_FS`,
`CONFIG_USB_CONFIGFS_F_FS`, and the Apple DWC3 in device role
(`apple-dwc3`, dual-role is upstream; `dr_mode` per-port).

Gadget setup is scripted: `fastboot/systemd/bin/initialise_configfs` +
`fastboot_udc_attach` bind the `ffs.fastboot` function to the UDC; the daemon
then opens `/dev/usb-ffs/fastboot/{ep0,ep1,ep2}` (see `device/usb_client.cpp`).

## USB device mode in u-boot — implemented

Turned out better than expected: Aurora's u-boot already ships
`drivers/phy/phy-apple-atc.c` (ATC Type-C PHY), `drivers/iommu/apple_dart.c`,
and `drivers/power/domain/apple-pmgr.c`. The only missing piece was glue
binding `apple,t*-dwc3` — added in `sources/u-boot/drivers/usb/dwc3/dwc3-generic.c`:

- `apple_ops` with `.glue_get_ctrl_dev = dwc3_flat_dt_get_ctrl_dev` (Apple
  nodes are flat — no child `snps,dwc3`)
- `.glue_configure` programs the Apple CIO registers (0xcd38–0xcd40, values
  from Linux `dwc3-apple.c`) and sets the USB2 PHY to device mode before
  DWC3 touches it (ordering requirement per the Linux driver)
- of_match: `apple,{t8103,t8112,t6000,t6020}-dwc3`

Verified: `u-boot.bin` builds with `fastboot usb`/`tcp`/`udp` (Ubuntu 24.04
arm64 VM). Untested on hardware — first-run risks: PHY mode ordering, DART
stream setup for gadget DMA, dr_mode handling (DT says `otg`).

## Protocol spec

`adroid-fastbootd/fastboot/PROTOCOL.md` (vendored AOSP spec).
