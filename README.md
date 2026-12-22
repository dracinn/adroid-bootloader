# (A)droid Bootloader

Bare-metal fastboot for Apple Silicon Macs — part of Evolution X on Apple
Silicon (`dracinn/evox-m1-manifest`). The Mac is the *device*; a host
machine runs the standard `fastboot` client (platform-tools, any OS). No
Linux or initramfs between m1n1 and the Android kernel — u-boot is the
entire firmware surface.

```
aura stage1 (m1n1-based, chainload)
   └─> u-boot stage2 (bare metal)
        ├─ `fastboot` command ──►  the whole flashing surface
        └─ booti ──► Android kernel Image + dtb + ramdisk
```

## Layout

| Path | What |
|---|---|
| `adroid-uboot/` | fastboot config fragment + dwc3-apple porting notes |
| `patches/aurora-u-boot/` | reviewable delta; canonical tree is `dracinn/u-boot` branch `adroid/dwc3-apple` |
| `uboot.pin` | pinned upstream `aurora-silicon/u-boot` base commit |
| `adroid-fastbootd/` | AOSP fastbootd fork (rpi-fastbootd lineage): protocol testbed + feature reference — the spec the u-boot ports are written against |
| `adroid-lima.yaml` | Lima (arm64 Ubuntu) build VM definition |
| `secureboot/` | `stage1-secure.macho` build (aura secure flavour + our keyblock); see its README |
| `PORTING.md` | architecture, components, what must live in u-boot |
| `APPLE-HW-NOTES.md` | t8103 register/protocol notes (ANS, RTKit, PMGR, DWC3+DART, SMC, AIC) |
| `WINDOWS-ON-M1.md` | coexistence contract with paulsmir/windows-on-m1 (install paths, GPT safety, boot.bin) |

## Sibling repos

`evox-device-apple-m1` (Android device tree), `evox-kernel-apple-m1`
(kernel delta, same pin model), `evox-apple-silicon` (distribution +
signed catalogs), `evox-orangefox-recovery` (recovery).
