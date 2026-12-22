# (A)droid Bootloader — u-boot side

Config fragment + notes for enabling fastboot in `aurora-silicon/u-boot`
(sparse checkout at `../sources/u-boot`).

## Apply

```sh
cd sources/u-boot
# full checkout needed to build; this fragment merges over the defconfig:
make apple_m1_defconfig
scripts/kconfig/merge_config.sh .config ../../adroid-uboot/fastboot.config
```

## Transport decision

| Path | Status |
|---|---|
| `fastboot tcp` / `fastboot udp` | built — needs a NIC u-boot can drive (USB-Ethernet dongle on a second port, or onboard Ethernet). Host: `fastboot -s tcp:<mac-ip>:5554 ...` |
| `fastboot usb` (gadget) | built — dwc3-apple glue patched into `sources/u-boot/drivers/usb/dwc3/dwc3-generic.c` (`apple_ops`: flat-DT ctrl dev via `dwc3_flat_dt_get_ctrl_dev`, Apple CIO register programming, USB2 PHY→device mode). **Untested on hardware** — expect enumeration/ordering bugs on first run; check `role-switch-default-mode` and DART stream setup if it doesn't enumerate. |

Supporting drivers all exist in Aurora's fork and auto-enable with the
uclasses in fastboot.config: `phy-apple-atc.c`, `apple_dart.c`,
`apple-pmgr.c` (power-domains + iommus are handled by the driver core
from the node properties).

`TCP_FUNCTION_FASTBOOT` needs `CONFIG_PROT_TCP` (via `CONFIG_WGET`) —
upstream doesn't select it; the fragment sets both.

## Flash backend

`CONFIG_NVME_APPLE=y` storage is a block device → `fb_block.c` handles
`flash`/`erase`. Keep `FASTBOOT_FLASH_MMC=n`; add partition aliases via
`fastboot_partition_alias_<part>` env vars in `board/apple/mac/mac.env` or
the bootflow.

## Files here

- `fastboot.config` — Kconfig fragment (merge into defconfig)
