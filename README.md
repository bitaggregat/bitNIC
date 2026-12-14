# Secure Christmas Card (bitNIC)

The **Secure Christmas Card** (internally *bitNIC*) is a tribute to our Secure
Network Card: instead of Ethernet frames, it spreads Christmas cheer. Eight white
LEDs on five channels, a red "beat" LED and a buzzer, driven by a RISC-V microcontroller you can
reprogram over USB-C.

## Hardware

**CH32V003F4P6**: 48 MHz RV32EC, 16 KB flash, 2 KB SRAM. The firmware is written
in C using [ch32fun](https://github.com/cnlohr/ch32fun) and can be updated over
USB-C via the [rv003usb](https://github.com/cnlohr/rv003usb) bootloader.

| Component         | Pin                     | Notes                                            |
|:------------------|:------------------------|:-------------------------------------------------|
| LED 1–5 (white)   | PC7, PC4, PC3, PC2, PC1 | Active-high                                      |
| LED (red, "beat") | PD6                     | Active-high                                      |
| Buzzer (passive)  | PD4                     | TIM2_CH1 PWM, low-side BSS138, flyback diode     |
| Button PLAY       | PC0                     | Active-low, external pull-up                     |
| Button BOOT       | PD7                     | Active-low, read by bootloader (NRST disabled)   |
| USB D− / D+       | PD2 / PD3               | Low-speed USB                                    |
| USB pull-up (DPU) | PD5                     | 1.5 kΩ to D−                                     |
| SWIO              | PD1                     | WCH-LinkE programming/debug                      |

Schematic, BOM, EasyEDA Pro project and datasheets are in
[`hardware/`](./hardware/) ([schematic PDF](./hardware/bitNIC-schematic.pdf)).

Press **PLAY** to start the song. Press again to pause and resume.

## Getting started

Clone with submodules and build `minichlink`
(needs libusb-1.0 and libudev headers):

```sh
git clone --recurse-submodules https://github.com/bitaggregat/bitNIC
cd bitNIC
make -C software/rv003usb/ch32fun/minichlink
```

Already cloned without submodules? Run `git submodule update --init --recursive`.

## Updating the firmware over USB-C

1. Build: `make -C software/bitNIC build`
2. Hold **BOOT** and plug in the card.
3. Flash (needs `sudo` unless the udev rules from
   `software/rv003usb/ch32fun/minichlink/99-minichlink.rules` are installed):

   ```sh
   sudo ./software/rv003usb/ch32fun/minichlink/minichlink -w software/bitNIC/bit_NIC.bin flash -b
   ```

## First-time setup (bare PCB)

Only needed for fresh boards or to change the bootloader configuration.
Connect a WCH-LinkE (GND, VCC, SWDIO → PD1; don't connect VCC while USB is
plugged in) and run [`software/flash.sh`](./software/flash.sh). It flashes the
bootloader, option bytes and application, with read-back verification.
Manually:

```sh
make -C software/bootloader flash
./software/rv003usb/ch32fun/minichlink/minichlink -w +a55aff00 option   # START_MODE=1, PD7 as GPIO
make -C software/bitNIC flash
```

Without the bootloader the card works fine, but every update then needs the
WCH-LinkE.

## Customizing

Everything lives in [`software/bitNIC/bit_NIC.c`](./software/bitNIC/bit_NIC.c),
a single cooperative main loop timed off SysTick.

**Song**: selected at the top of the file:

```c
#define SONG  song_we_wish_you_a_merry_christmas
#define TEMPO 140   // quarter notes per minute
```

Songs are `const note song_...[]` arrays in
[`songs/weihnachtslieder.h`](./software/bitNIC/songs/weihnachtslieder.h). Each
entry is `{ frequency, duration }`: a note macro (`NOTE_C5`, `NOTE_FS5`, …) or
`NOTE_NONE` for a rest, and the duration as a divisor of a whole note
(4 = quarter, 8 = eighth); negative means dotted.

**LED pattern**: `pattern[]` in `blink_white_leds()`. Each byte is a bitmask
over LEDs 1–5 (bit 0 = LED 1), e.g. `22` = `0b10110` → LEDs 2, 3 and 5.

**Idle breathing**: `FADE_STEP_MS` (speed), `FADE_PERIOD` (breath length),
`FADE_OFFSET` (phase shift between LEDs).
