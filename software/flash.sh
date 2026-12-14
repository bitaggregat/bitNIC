#!/usr/bin/env bash
# Initial setup + full read-back verification of a bitNIC board via WCH-LinkE.
# Wiring: GND -> GND, VCC -> VCC, SWDIO -> PD1
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

RV003USB=rv003usb
MINICHLINK_DIR=$RV003USB/ch32fun/minichlink
MINICHLINK=$MINICHLINK_DIR/minichlink
BOOTLOADER_DIR=bootloader
APP_DIR=bitNIC
BOOTLOADER_BIN=$BOOTLOADER_DIR/bootloader.bin
APP_BIN=$APP_DIR/bit_NIC.bin

# Submodules (rv003usb and its nested ch32fun) must be checked out
if [[ ! -f $RV003USB/ch32fun/ch32fun/ch32fun.mk ]]; then
  git submodule update --init --recursive -- "$RV003USB"
fi

# Build minichlink if missing
[[ -x $MINICHLINK ]] || make -C "$MINICHLINK_DIR"

OPTION_HEX="a55aff0000ff00ffff00ff00ff00ff00"

# ---------------------------------------------------------------- flash
make -C "$BOOTLOADER_DIR" flash
"$MINICHLINK" -w "+${OPTION_HEX:0:8}" option   # only RDPR+USER, rest is preserved
make -C "$APP_DIR" flash

# ---------------------------------------------------------------- verify
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0

# verify <name> <address> <expected-file>
verify() {
  local name=$1 addr=$2 want=$3
  local size; size=$(wc -c < "$want")
  "$MINICHLINK" -r "$TMP/$name.bin" "$addr" "$size" > /dev/null 2>&1
  if cmp -s "$want" "$TMP/$name.bin"; then
    printf '  %-10s OK   (%5d bytes @ %s)\n' "$name" "$size" "$addr"
  else
    printf '  %-10s FAIL (%5d bytes @ %s), first differences (offset, want, got; octal):\n' \
      "$name" "$size" "$addr"
    cmp -l "$want" "$TMP/$name.bin" | head -8 | sed 's/^/      /'
    fail=1
  fi
}

printf '%s' "$OPTION_HEX" | xxd -r -p > "$TMP/option_expected.bin"

echo "Verifying device contents:"
verify bootloader 0x1FFFF000 "$BOOTLOADER_BIN"
verify app        0x08000000 "$APP_BIN"
verify option     0x1FFFF800 "$TMP/option_expected.bin"

"$MINICHLINK" -b > /dev/null 2>&1   # reboot so the board runs normally afterwards

if (( fail )); then
  echo "VERIFICATION FAILED" >&2
  exit 1
fi
echo "All regions match."
