# The scripts

Python 3 programs, in `source/scripts`, run on the PC. The start of each says how it is used.

| Script | Does |
| --- | --- |
| `control.py`, `machine.py` | Controls the emulator, on the board, or the PC with `-r` |
| `getroms.py [directory]` | Gets the firmware, and checks it : [roms.md](../roms.md) |
| `f256test.py [names]` | The automatic tests |
| `flash.py` | Puts GitHub's build on the board |
| `boardlog.py` | Shows the board's log for a time, resetting it first |
| `bin2c.py` | Makes a C file of a binary one |

## The automatic tests

```
python3 source/scripts/f256test.py
```

It takes about 30 seconds, and says "All passed". It needs `build/f256`, `64tass`, and the firmware. With words, it does only those with one of them in their names. Each has its own storage, in `build/tests`.

| Test | Of |
| --- | --- |
| `dormann6502`, `dormann65c02`, `dormann65816` | Klaus Dormann's functional tests, in the F256's own memory map. They are left out if `build/dormann-7954e2d...` isn't there : it is a clone of https://github.com/Klaus2m5/6502_65C02_functional_tests at that commit |
| `memory`, `memory816`, `expansion` | `tests/machine/memory.asm`, `expansion.asm` : the MMU, its four LUTs, I/O pages, flash, code across two slots, the expansion RAM |
| `second`, `secondjr`, `secondslow` | `tests/machine/second.asm` : the K2's and Jr2's 2MB, DMA there, the second flash, and Timer 0 with each clock |
| `system` | `tests/machine/system.asm` : 49 checks of the arithmetic, DMA, timers to the cycle, interrupts in ten frames, the clock, random numbers, the serial port joined to itself, and pads (with none there) |
| `pictures`, `pictures70` | 30 random pictures : text, borders, the cursor, gamma, bitmaps, tiles, sprites, layers and the mouse pointer, with a pixel in 84 compared with a model in the script. **The model is from the manual, but by the same author**, so it finds mistakes in the C, and not in what the manual was thought to mean |
| `psg`, `psgmono`, `sid`, `opl3`, `opl3jr`, `sidk2`, `opl3k2` | A note from each chip is recorded, and its pitch counted |
| `basic`, `basic816`, `keys`, `keysjr`, `keysk2`, `keysjr2` | The kernel and BASIC, and every sort of key |
| `card`, `directory` | Saving, loading and `dir` |
| `programs`, `cartridge` | Each sort of file starts |
| `matrix` | The keyboard's rows and columns, read by a program from either side |
| `mouse`, `joystick`, `pads` | Moved by the control link, and read by SuperBASIC |

The results that `memory.asm` and `system.asm` look for were worked out from the manual, not from what the emulator did.

## The CPUs' opcodes

```
make -C source/shared/parts/65c02/test
make -C source/shared/parts/65816/test
```

The SingleStepTests project's tests (https://github.com/SingleStepTests) of each opcode : registers, memory and cycles after one instruction. The first few hundred for each are downloaded, 100MB or so, into `build/tests/opcodes`.

| | Tests | Failed | Another number of cycles |
| --- | --- | --- | --- |
| 65C02 | 105,438 | 0 | `$5C` : 8, as the data sheet has, not 4 |
| 65C816 | 156,919 | 0 | `WAI`, `STP` : 3, as the data sheet has, not 4 |

There are none for the 65C02's `WAI` and `STP`. `make -C source/shared/parts/sid/test test` is the SID's own.

## By hand

Options for tests : `-test <file>` runs a program instead of the kernel until its `STP`, `-dump` saves all of the memory, `-screenshot` the display, and `-frames` ends it. `help.txt` has them all.
