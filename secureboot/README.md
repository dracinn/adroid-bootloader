# secureboot — stage1-secure.macho

`stage1-secure.macho` is aura's *secure-flavour* Stage 1: the same m1n1-based
chainloader as the common `stage1.macho`, but with an `AURORA-S1-KEY01`
keyblock (owner's Ed25519 keys) that turns on signature verification of the
next stage before it is chainloaded. The installer enrolls it into the boot
policy when the owner picks their own signing key instead of the published
one.

## Build

```sh
./build-stage1-secure.sh        # -> out/stage1-secure.macho
```

Checks out `aurora-silicon/aura` at `aura.pin` in a colon-free scratch dir
(rustc rejects paths containing ':', and this workspace lives under one),
builds with `CHAINLOADING=1 SECBOOT=audit SECBOOT_FLAVOUR=secure
SECBOOT_PUBKEY=stage1-ed25519.pub`, fills the keyblock via
`tools/secboot_sign.py fill-keys`, and wraps the raw image with
`tools/macho_boot_object.py`.

Requires: brew `llvm` + `lld`, `gmake` (macOS `make` is too old), rustup +
`aarch64-unknown-none-softfloat` + `rust-src`.

## Keys

| file | role |
|---|---|
| `stage1-ed25519.pub` | raw 32-byte Ed25519, key id `e8d67b664fae34d9` |
| private half | `dracinn/evox-release-keys` → `stage1-ed25519.key` — never here |

Same key is published at `evox-apple-silicon/keys/stage1-ed25519.pub`.

Keyblock as shipped: version 1, count 1, min-secver 1, flags 0. No enforce
flag — enforcement is the owner's install-time choice (`secboot_sign.py
fill-keys --enforce` or the Recovery app), and an audit build still refuses
what it cannot verify once enforce is set.

## The full secure chain

Stage 1 verifies signed payloads (`AURORA-S1-PAY01` blocks) embedded in or
alongside the next-stage image. Sign the Stage 2 we ship (`m1n1/boot.bin`
= u-boot) with:

```sh
python3 aura/tools/secboot_sign.py sign-payloads \
  --key stage1-ed25519.key <boot*.bin> ...
python3 aura/tools/secboot_sign.py sign-image ...
```

(one signing pass covers every `boot-*.bin`/`boot-ctxr*.bin` the ESP carries).

`secboot_sign.py` is vendored upstream (pure-Python RFC 8032) — run it from
the aura checkout; the private key comes from `evox-release-keys`.

## Installer contract (aurora-installer)

`check_secure_stage1_macho` requires: Mach-O fileset object, no
`__TEXT_BOOT_EXEC`, raw image at `__TEXT_EXEC` file offset `0x10000`,
exactly one `AURORA-S1-CFG01` config block and one `AURORA-S1-KEY01` key
block. `build-stage1-secure.sh` asserts all of this post-build.

The ESP ships both `aurora/stage1.macho` (published-key chain) and
`aurora/stage1-secure.macho` (owner-key chain); the config block is filled at
install time with the ESP UUID + `;m1n1/boot*.bin` path, and the Recovery
app enrolls whichever the owner chose.
