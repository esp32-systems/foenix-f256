# Plans

What was asked for, the decisions, what is reused, and what is done.

## What the owner asked for

"Create a foenix f256 emulator" (31st December 2026), in the same mould as the others : `/aux/systems/common/reference.md`.

## Decisions

| | |
| --- | --- |
| **The main model** | The F256K : 65C02 at 6.29MHz, 512K RAM, 512K flash, the keyboard on a second 6522, two SIDs in the FPGA, and an OPL3. The F256Jr is an option (`-model jr`) : PS/2 keyboard, no OPL3 |
| **The processor** | A 65C02. The 65C816 is an option (`-c816`), as the first FPGA has it : its 64K goes through the MMU, and the bank in an address isn't used |
| **Not the second generation** | The K2 and Jr2 (a flat 24 bit map, 2MB, an LCD, twice the speed) are other machines. See "Put off till later" |
| **Firmware** | The official release, 2025.13, whose parts are separate 8K files, as `/systems/roms/foenix-f256`. None is in the repository : the kernel is GPL, and the release has no licence for all of it |
| **The base** | `commander-x16`, the nearest machine : a 65C02 or 65C816, a 6522, an SD card by SPI, sound queued with times, and a picture of 640 x 480 stretched 1.5 times. The shared parts are the newer ones of `mc-10` |
| **Time** | Counted in the CPU's cycles, 6,293,750 a second : a quarter of the video's dots. A line is 200 cycles, so nothing is ever a fraction |
| **Colours** | The machine has 24 bit colours, so the picture is made in 24 bits all the way to the display |

## What is reused

| From | What |
| --- | --- |
| `commander-x16`, at `2bcb415` | `cpu65c02` and its debugger, `cpu65816`, `via`, `control`, the application, and as a pattern (written again) the machine's files |
| `mc-10`, at `b017b8b` | `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `roms`, `network`, the runtime, the build system, `control.py` |
| `commodore-65`, at `c6d5025` | `sid`, which has the fix for loud sounds |

## Phases

### 1. The plan, and the framework
- [x] The directory, `plans.md`, `hardware.md`
- [x] The framework renamed, building for the PC

### 2. The processor
- [x] The 65C02 passes Klaus Dormann's tests in the F256's own memory map
- [x] The 65C816 passes too

### 3. Memory and what interrupts
- [x] MMU : four LUTs, editing them, the I/O pages
- [x] Interrupt controller, timers, clock chip, random numbers, arithmetic, DMA
- [x] ROMs loaded from the storage, listed if they are missing
- [x] **Done when** the kernel gets to SuperBASIC

### 4. The picture and the keyboard
- [x] Text, cursor, border, fonts, doubled characters, 70Hz
- [x] Bitmaps, tile maps, sprites, layers, the mouse pointer, gamma
- [x] The F256K's keyboard, and PS/2 keyboard and mouse
- [x] **Done when** a typed program runs

### 5. Files
- [x] SD card images, and making a new one
- [x] A directory of the PC as an SD card
- [x] Programs started from the PC : .pgz, .pgx, .kup and .bas
- [x] Cartridges, and the 256K expansion

### 6. Sound
- [x] PSGs
- [x] SIDs
- [x] OPL3

### 7. The rest of the application
- [x] Menu and settings
- [x] Debugger, and `control.py`
- [x] Serial port, joysticks, pads

### 8. Tests
- [x] The machine's own test programs, with results that are worked out
- [x] Programs from outside, and their pictures looked at

### 9. The board
- [x] It compiles. (It is not to be uploaded : the owner hasn't said that the board is free.)

### 10. Documents
- [x] All of those in `reference.md`

## Put off till later

Questions that would have been asked, and what was done meanwhile.

| Question | Meanwhile |
| --- | --- |
| Are the K2 and Jr2 wanted ? | No : they are other machines, and would be more than another option |
| May it be put on GitHub, as the others are ? | It is only here. `github.md` has what to do |
| May it be tried on the board ? | It is only compiled |
| Should the IEC bus have a drive ? | Its registers are there, with nothing on it |
| Should the firmware's MIT parts be built in, so that only the kernel has to be fetched ? | None is. It is one download either way |
| Is `cpu65c02`'s decimal subtraction to be put right in the other projects ? | The owner said yes (31st December 2026), and it is done in all six |
