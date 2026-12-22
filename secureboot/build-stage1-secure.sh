#!/bin/bash
# Build stage1-secure.macho: aura's secure-flavour Stage 1 with the EvoX
# stage-1 keyblock filled, wrapped in a Mach-O boot object.
#
#   ./build-stage1-secure.sh [out-dir]
#
# Needs: brew llvm + lld, gmake (>=4.3, macOS `make` is 3.81 and fails on
# aura's &: grouped targets), a rustup toolchain with rust-src and
# aarch64-unknown-none-softfloat.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-$HERE/out}"
PUBKEY="$HERE/stage1-ed25519.pub"
AURA_PIN="$(cat "$HERE/aura.pin")"

# The workspace path can contain ':' which rustc/cargo reject; always build
# in a colon-free scratch copy.
SCRATCH="$(mktemp -d /tmp/aura-secure.XXXXXX)"
trap 'rm -rf "$SCRATCH"' EXIT

git clone -q https://github.com/aurora-silicon/aura.git "$SCRATCH/aura"
git -C "$SCRATCH/aura" checkout -q "$AURA_PIN"

gmake -C "$SCRATCH/aura" -j"$(sysctl -n hw.ncpu)" \
  CHAINLOADING=1 \
  SECBOOT=audit \
  SECBOOT_FLAVOUR=secure \
  SECBOOT_PUBKEY="$PUBKEY"

# Fill the AURORA-S1-KEY01 block: our release key, lowest security version 1,
# no --enforce (enforcement is the owner's install-time choice — an audit
# build still refuses what it cannot verify once enforce is set).
python3 "$SCRATCH/aura/tools/secboot_sign.py" fill-keys \
  --pub "$PUBKEY" --min-secver 1 \
  "$SCRATCH/aura/build/aura.bin" "$SCRATCH/aura/build/stage1-secure.bin"

# Wrap in the Mach-O boot object (fileset, no __TEXT_BOOT_EXEC — iBoot enters
# it directly, same as the common stage1.macho).
python3 "$SCRATCH/aura/tools/macho_boot_object.py" \
  "$SCRATCH/aura/build/stage1-secure.bin" "$SCRATCH/aura/build/stage1-secure.macho"

mkdir -p "$OUT"
cp "$SCRATCH/aura/build/aura.bin" "$OUT/stage1-unfilled.bin"
cp "$SCRATCH/aura/build/stage1-secure.bin" "$OUT/stage1-secure.bin"
cp "$SCRATCH/aura/build/stage1-secure.macho" "$OUT/stage1-secure.macho"

# Verify: exactly one config block + one key block, our pubkey inside.
python3 - "$OUT/stage1-secure.macho" "$PUBKEY" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
pub = open(sys.argv[2], 'rb').read()
assert d[:4] == b'\xcf\xfa\xed\xfe' and int.from_bytes(d[12:16], 'little') == 12
assert b'__TEXT_BOOT_EXEC' not in d[:0x8000]
assert d.count(b'AURORA-S1-CFG01\0') == 1 and d.count(b'AURORA-S1-KEY01\0') == 1
i = d.index(b'AURORA-S1-KEY01\0') + 16
ver, count, msv, flags = struct.unpack_from('<4I', d, i)
assert ver == 1 and count == 1 and d[i + 16:i + 48] == pub
print(f'stage1-secure.macho OK: keyblock v{ver} count={count} minsecver={msv} flags={flags:#x}')
PY
