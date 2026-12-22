# (A)droid Bootloader ↔ paulsmir/windows-on-m1 compatibility

Reviewed `paulsmir/windows-on-m1` (main, sparse: docs/tools/scripts/config).
This file records how the fastboot stack integrates with that project's
boot chain, install flow, and operating discipline.

## Their chain (as verified in-tree)

| Stage | Mechanism | Source |
|---|---|---|
| OS entry | Official Asahi installer, "UEFI environment only" entry | `documentation/INSTALL.md` |
| Stage-2 install | `<ESP>/m1n1/boot.bin` replaced atomically (backup → sibling → rename → restore) | `scripts/install-esp.sh` |
| boot.bin format | `ASIWINGU`: m1n1 macho + 64-byte manifest (magic, flags, layout_version) + LZMA Mu FD | `standalone_image.py`, `bootstrap_image.py`, `tools/pack_boot.py` |
| Assisted launch | host Mac → m1n1 USB proxy (dwc3 CDC) → `chainload.py` + `run_uefi.py` → hv + Mu → Windows | `run_uefi.py`, `m1n1_windows/proxyclient` |
| Guest memory contract | phys_base `0x850000000`, ramdisk `0x860000000`+1GiB, adt `0x851000000`, boot_args `0x8533e8000` | `config/j313-guest-layout.json` |
| Windows install today | WinPE `diskpart` + DISM + bcdboot; driver updates via SSH/PowerShell | `docs/installer/DESIGN.md` |
| Target hardware | J313 (MacBook Air M1, t8103) only | README |

## Integration paths

### 1. Standalone fastboot recovery (non-destructive)

Package the recovery payload as a `boot.bin` (m1n1 stage-2 + u-boot
fastboot — bare metal, no Linux layer per project rule) and install with
their own tooling:

```
scripts/install-esp.sh install --disk diskXsY --image adroid-recovery-boot.bin
# rollback:
scripts/install-esp.sh restore --disk diskXsY
```

`install-esp.sh` is format-agnostic (copies `boot.bin` with backup + atomic
rename), so **it works unmodified**. Two install modes:

- *Shared entry* (simplest): replace `<ESP>/m1n1/boot.bin` on their UEFI env
  entry; their original is backed up at `/var/backups/m1n1-windows/` by the
  script and restored on rollback.
- *Separate entry* (cleaner): a second Asahi "UEFI environment" OS entry
  carrying the fastboot recovery, leaving the Windows entry untouched.

### 2. Assisted fastboot (zero install)

Mirror `run_uefi.py`'s flow: m1n1 USB proxy → chainload stage-2 m1n1
payload carrying u-boot → u-boot runs `fastboot` (tcp/udp via a
USB-Ethernet dongle today, USB gadget once dwc3 device-mode lands).
Useful for experiments on machines where no recovery entry is installed.
No Linux and no initramfs in this path — the payload is bare metal.

Upstream m1n1 provides the transport side — no new code required:

```
# on the host Mac, from an m1n1 proxyclient checkout:
python3 proxyclient/tools/chainload.py build/m1n1.macho   # m1n1 stage-2
# (u-boot payload via the Asahi u-boot packaging path — not the stock
#  m1n1 payload scanner, which only accepts kernel/FDT/cpio/vars)
```

### 3. USB coexistence contract

The m1n1 proxy and the fastboot gadget share the same DWC3 and the same cable.
**They cannot be up simultaneously** — starting the fastboot gadget
re-enumerates USB and kills the proxy link. Therefore:

- u-boot `fastboot usb`: usable only after the payload takes over USB
  (proxy already handed off). Assisted-launch flow tolerates this because
  `run_uefi.py`'s hv config completes before the guest owns the port.
- `fastboot tcp/udp` in u-boot needs a NIC (USB-Ethernet dongle) — orthogonal
  to the dwc3 conflict, and the fallback transport while dwc3 device-mode
  is unproven on hardware.

## Commands that serve their workflow

Our Mac-specific additions map directly onto their operating rules:

| Their need (AGENTS.md) | fastboot command |
|---|---|
| "Record the live J313 ADT" (rule 1, every hardware question) | `fastboot oem adt /` — browse/dump `/proc/device-tree` without booting an OS |
| NVMe/ANS introspection | `fastboot oem nvme` |
| SoC/board identification | `getvar chip-id` → `t8103`, `getvar board-id` → `j313` |
| Driver-package staging without WinPE/SSH | `oem download-file`/`upload-file` + `oem mount` — NTFS via ntfs3, inject driver packages into the Windows volume offline |
| GPT surgery | `oem partinit`/`partapp` — **guarded**, see below |

## Safety contract

Their SSD layout mixes macOS APFS + Asahi partitions + ESP + Windows NTFS +
recovery. The fastboot `oem partinit`/`partapp`/`flash` surfaces can
rewrite the GPT. Rules we must enforce (implemented in `adroid-fastbootd`
as reference; production port goes into u-boot's GPT-write/flash paths):

1. **Implemented (daemon, port pending to u-boot)**: `oem partinit`/
   `partapp` scan the target's GPT for protected type GUIDs (APFS
   container/ISC/Recovery, CoreStorage, Apple Boot/HFS+, ESP, Windows
   basic/reserved/RE) and **refuse** unless the operator has run
   `oem unsafe-allow-gpt` (session-scoped). Verified on a loop device
   carrying a synthetic APFS partition: refuse → arm → write commits.
2. `flash`/`erase` should target named partitions only; raw whole-disk
   offsets (e.g. an APFS container extent) are not validated today.
3. `oem mount` on NTFS must be read-write-capable ntfs3 for driver staging,
   but mount-only read for macOS HFS/APFS (unsupported → refuse). NOTE:
   a mount/file-transfer surface has no bare-metal equivalent yet —
   either stays a daemon-side dev tool or needs a u-boot fs+NTFS story.
4. Their artifact discipline (SHA-256 manifest per artifact, recorded before
   launch) applies to our images too — hash every boot.bin/recovery image
   we ship; mirror `tools/artifact_manifest.py` conventions if we produce
   image manifests.

## What we do NOT reuse

- `m1n1_windows` submodule: their hv/proxyclient is Windows-guest-specific;
  the dwc3 gadget code lineage is shared with aurora m1n1 which we already
  ported from. No diff needed.
- Their `guest_layout` contract: only relevant to the Windows hv guest; a
  fastboot recovery payload uses standard m1n1 payload memory rules, not the
  expanded-RAM Windows layout.
- Mu: no fastboot path exists there; our u-boot covers the bootloader stage.

## Open work flagged by this review

- [x] GPT guard in fastbootd: `partinit`/`partapp` refuse to modify a disk
      carrying protected partition types unless `oem unsafe-allow-gpt` armed
      — **port to u-boot pending** (bare-metal rule)
- [x] Assisted launch — upstream m1n1 `proxyclient/tools/chainload.py`
      provides the transport; target payload is now u-boot (bare metal),
      not the Linux+initramfs `linux.py` path originally documented
- [x] boot.bin packer — `adroid-fastbootd/tools/pack-recovery.py` produces
      the standard m1n1 payload sequence (m1n1 + FDT + initramfs + kernel,
      verified byte-exact vs `src/payload.c` scanner). `install-esp.sh`
      installs it unmodified. Note: ASIWINGU is *their* fork's Mu-FD
      wrapper — not needed for stock-m1n1 payloads
- [ ] u-boot as m1n1 payload: the payload scanner only accepts kernel/FDT/
      cpio/vars — u-boot.bin does NOT fit. u-boot fastboot therefore needs
      either a u-boot-in-Image-header wrapper or to boot via the standard
      Asahi u-boot slot (which already is a m1n1-managed payload format —
      check how Asahi packages u-boot in its boot.bin before hardware test)
