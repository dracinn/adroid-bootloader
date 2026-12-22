# Apple Silicon (J313 / t8103) hardware notes for (A)droid

Hardware facts distilled from `paulsmir/windows-on-m1` — their Windows
drivers had to touch nearly every t8103 block, and they documented the
contracts well. **J313/M1-specific values; do not generalize to other
models.** Their `m1n1_windows`/`mu` submodules are not populated in our
checkout, so register facts are doc transcriptions pinned to upstream
commits — verify against `sources/m1n1/` + live ADT before trusting them
on hardware.

Boot-chain / install integration lives in `WINDOWS-ON-M1.md`; this file
is the hardware reference.

## ANS (Apple NVMe) — fastboot flash backend

Most important subsystem for fastbootd `flash`/`erase`/`oem nvme` and the
GPT-protection work.

- **No DART on t8103 ANS.** PRPs and NVMMU TCBs take *raw physical
  addresses*. The only filter is `sart-ans`, which protects only RTKit
  shared-memory buffers — payload DMA is unfiltered physical bus-master.
  A bug can corrupt *any* partition, not just the target. (Evidence:
  `investigation/ans/ANS_DMA_ADMISSION_CONTRACT.md`,
  `config/j313-ans.json`.)
- MMIO: controller `0x27bcc0000`+0x40000 (`/arm-io/ans` reg idx 3),
  ASC coproc `0x277400000`+0x4000, SART `0x27bc50000`+0x10000.
  Completion IRQ: AIC 590, level/active-high.
  Power domains: `ps_ans2` + `ps_apcie_st` (must be on before any MMIO).
- Controller regs: boot status `0x1300` = `0xde71ce55` when RTKit is up;
  linear-SQ enable `0x24908` bit0; SQ doorbells ASQ `0x2490c` / IOSQ
  `0x24910` (write carries the tag); CQ doorbells `0x1004`/`0x100c`;
  max-pending `0x1210` = `(64<<16)|64`.
- **NVMMU** (in-controller translation unit): TCB count−1 `0x28100`,
  ASQ TCB base `0x28108`, IOSQ TCB base `0x28110`, TCB invalidate
  `0x28118` (write tag). TCB status offset conflict: Linux reads
  `0x28120`, m1n1 legacy path reads `0x29120` — unresolved; test both.
- **Every command needs a 128-byte TCB**, even non-DMA: opcode,
  dma_flags (bit0 FROM_DEVICE / bit1 TO_DEVICE), cmd id, **length = NLB
  (logical blocks, not bytes)**, prp1 @+24, prp2 @+32, AES IV @+56.
  Admin op `0xD8` goes through SART, not PRPs.
- Tags: 64 shared, 2 reserved admin slots, 1 admin + 1 I/O queue.
  FREE→PREPARED→IN_FLIGHT→COMPLETED→FREE.
- Granularity trap: CPU granule is 16 KiB but **ANS PRPs are 4 KiB**;
  LBA = 4 KiB; max transfer 128 KiB (≤33 data pages, one PRP list, no
  chained lists). CQE DWORD2 carries no SQID — pick tagset by source CQ.
- SARTv2: cfg regs `0x00+4i` = flags[31:24]|size-in-4KiB[23:0], paddr
  `0x40+4i`, 16 entries; iBoot-set flag entries are protected, never
  free them. Version from ADT `sart-version`.
- Known flakiness: "lost first completion" observed; PA stays pinned
  from TCB publish until completion *and* successful TCB invalidate.

## RTKit coprocessor lifecycle (ANS, AGX gfx-asc, SMC — same protocol)

Generic Apple pattern, reusable for any ASC device:

```
SET_IOP_PWR(INIT=0x220) → IOP HELLO(min,max) → HELLO_REPLY(v∈11..12)
→ EPMAP bitmaps → IOP_PWR_ACK → SET_AP_PWR(ON=0x20) → ack
→ STARTEP(0x20) → INITIALIZE
Quiesce: SET_AP_PWR(QUIESCED=0x10) then SET_IOP_PWR(QUIESCED)
```

Mgmt ep 0; crashlog 1, syslog 2, debug 3, ioreport 4, oslog 8,
tracekit 0xa, app 0x20. **A crashlog-buffer request after boot means the
coprocessor crashed — firmware force-reboots the machine within
seconds.** (Evidence: `docs/drivers/power/PWR1_DESIGN.md`.)

## PMGR power domains — the cardinal bring-up rule

- **MMIO access in a gated domain raises an SError.** Always power the
  domain first: `TARGET[3:0]` write + poll `ACTUAL[7:4]`==`0xF` at the
  psreg = `pmgr.devices[]` base +0x100 + `id<<3`.
- Ordering: `gfx-asc` before `sgx`; `apcie_gp` before `dart-apcie0`.
  No proven software path restores cold GPU state — firmware restart
  needs a physical reboot.

## DWC3 USB + DART — fastboot gadget path

Relevant to `adroid-uboot` dwc3-apple bring-up (see PORTING.md "USB
device mode in u-boot"):

- Two USB-C controllers; viable split = **one port gadget (fastboot),
  other stays host-mode**. That is what windows-on-m1 does (proxy gadget
  vs guest xHCI).
- `dart-usb0/1` exist and can be iBoot-locked; xHCI DMA needs an IOVA
  window programmed via its DART (T8020: 16 streams, 32-bit IOVA→36-bit
  PA, 16 KiB pages, 4 TTBR/stream; CONFIG bit15 = iBoot-locked,
  unprogrammable; ERROR `0x40` logs faulting stream+addr).
- Their proxy transport (CDC-ACM, single-owner req/reply + async events)
  is a working precedent for a debug/control channel on the gadget port.

## AIC / timers

- No hardware GIC — **AIC**; timers and fast IPIs arrive as FIQs.
  `CNTx_CTL_EL02.ISTATUS` is the physical assert line; phys timer INTID
  17, virt timer INTID 18.
- u-boot fastboot is polling so this mostly doesn't matter; it matters
  for the recovery kernel's platform drivers (level-vs-edge handling,
  IRQ routing AIC n → Linux IRQ n).

## SMC / PMU — `reboot`, `oem poweroff`, battery

fastbootd's `reboot` works via Linux, but these give the correct Apple
power primitives if ever needed in firmware:

- SMC ASC `0x23e400000`+0x4000, mailbox `0x23e408000`, SRAM
  `0x23fe00000`+0x100000, AIC IRQs 400–403. 64-bit msg: cmd[7:0],
  id[15:12], size[23:16], wsize[31:24], arg[63:32]=key FourCC.
  CMDs: READ 0x10, WRITE 0x11, KEY_BY_INDEX 0x12, KEY_INFO 0x13, INIT
  0x17, RW_KEY 0x20. >4-byte reads land in the SRAM buffer.
- Power off: `MBSE=offw` + PMU NVMEM `boot_stage=0`/`shutdown_flag=1`
  (else it reboots), then `MBSE=off1`. Restart: `MBSE=rest`, `MBSE=phra`.
- RTC: `CLKM` key = 48-bit counter @ 2^15 Hz + PMU `rtc_offset`.
- **SMC GPIOs drive power rails** (e.g. `smc_write_u32(gpio_key,
  0x800001)`); Wi-Fi pwren = SMC GPIO 13 — same mechanism could matter
  for device rails.
- Battery keys for `getvar battery-*`: B0FC/B0RM/B0DC mAh, B0AV mV,
  B0AC mA, B0AP mW, B0AT 0.1K, B0CT cycles, BUIC %.

## ADT discipline (borrowed, matches our `oem adt`)

- Node *enumeration order* is meaningless; addresses and IRQ order are
  significant. Always resolve `/arm-io/*` from the *live* ADT and
  contract-check before MMIO — never hardcode a synthetic address as if
  it were hardware.
- iBoot leaves 13 DART/carveout regions inside usable RAM; exclude them
  from any DMA or buffer allocation.
- Useful `/chosen`+node props for the Android port:
  `mac-address-wifi0`, `mac-address-bluetooth0` (byte-reversed),
  `wifi-calibration-msf`, `bluetooth-taurus-calibration*`,
  `pci-max-payload-size`, `pwren-gpios`, `clock-gates`.

## Secondary CPUs

- Start = write **RVBAR = entry & ~0xfff** per non-running CPU, then the
  entry mechanism. 8 cores: Icestorm 0–3 (E), Firestorm 4–7 (P).
- P-cluster P-state = PMGR write + BUSY poll; max non-turbo P12 =
  2988 MHz (turbo states rejected). `tools/j313_cpufreq.py`.

## Sparse-checkout gaps

Register values above are transcriptions into windows-on-m1 docs, not
from populated `m1n1_windows/src/`. For ground truth use
`sources/m1n1/` (aurora-silicon) + Linux `t8103.dtsi` +
`sources/linux/drivers/nvme/host/apple.c`. Flagged unresolved: TCB
status `0x28120` vs `0x29120`; ANS mailbox IRQ semantics (AIC 583–586).
