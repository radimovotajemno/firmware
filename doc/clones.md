# RP2040-Zero clones that do not start

Some RP2040-Zero clones do not run the stock `pmczero.uf2`. This fork adds one
build option, `FLASH_CLKDIV`, that makes them work.

## Symptom

After the stock firmware is copied to the board in BOOTSEL mode:

- the board no longer shows up on the PC at all (no drive, no serial port),
- the LED stays dark,
- nothing is created on the SD card (`.sd2psx` and `MemoryCards` are missing).

BOOTSEL mode itself still works, and so does a MicroPython UF2 on the same
board. If that is what you see, the board is fine and the firmware simply
never gets past its first instructions.

## Cause

The firmware raises `clk_sys` to 240 MHz (`src/main.c`). The Pico SDK's default
second stage bootloader (`boot2_w25q080`) sets the flash clock to `clk_sys / 2`,
so the QSPI flash is then read at 120 MHz. The flash chips on some clones do not
manage that. As soon as the clock is raised, code fetched from flash is garbage
and the firmware crashes before USB or the LED come up.

With a divider of 4 the flash runs at 60 MHz and the firmware starts normally.

## Building

Add `-DFLASH_CLKDIV=4` to the usual build:

```sh
git submodule update --init --recursive
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release \
      -DVARIANT:STRING=PMCZero -DDEBUG_USB_UART:BOOL=OFF \
      -DFLASH_CLKDIV=4
ninja -C build
```

The result is `build/pmczero.uf2`. Flash it like any other UF2: hold BOOT,
plug in USB, copy the file to the `RPI-RP2` drive.

`FLASH_CLKDIV` must be an even number. Leaving it empty keeps the SDK default,
so builds for genuine boards are unchanged. The option works with every
`VARIANT`, it only changes the 256-byte boot2 block at the start of the image.

If a board still does not start with a divider of 4, the next thing to try is
the SDK's slowest, most compatible bootloader. This combination is untested:

```sh
      -DPICO_DEFAULT_BOOT_STAGE2=boot2_generic_03h -DFLASH_CLKDIV=6
```

## Tested hardware

| Board | Flash | Result |
| --- | --- | --- |
| CreatAll RP2040-Zero (sold by GME, Czech Republic, item 1518920) | 2 MB | stock firmware dead, `FLASH_CLKDIV=4` works |

The board runs as an internal MMCE device in a PS2 Slim SCPH-70004 (GH-032-24),
without PSRAM. Measured with the same `mmceman` driver that NHDDL uses:

| Setting | Sequential read |
| --- | --- |
| driver default (5 wait cycles after /ACK) | 1279 kB/s |
| 0 wait cycles (what Neutrino uses in game) | 1755 kB/s |

Repeated reads returned identical data at every setting, so the slower flash
clock costs nothing that shows up on the memory card bus.

The full build log of that console, wiring and the benchmark tool are in
[radimovotajemno/ps2-slim-internal-mmce](https://github.com/radimovotajemno/ps2-slim-internal-mmce).
