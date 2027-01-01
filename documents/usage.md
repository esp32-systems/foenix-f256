# Getting started

This emulates the Foenix F256K, F256Jr, F256K2 and F256Jr2. It starts in SuperBASIC, as they do.

There are two ways to run it, from the same code :

- **The PC** : a window, on Linux or Windows.
- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard and an SD card.

What is different from a real one is in `limits.md`.

## What you need

- **The F256's firmware**, which isn't included. `python3 source/scripts/getroms.py` gets it for the PC. See `roms.md`.
- For the PC : make, CMake, a C compiler, Python 3, and SDL3's development files.
- For the board : PlatformIO. The first build downloads ESP-IDF, a few GB.
- For `control.py` with the board : pyserial (`pip install pyserial`).

## Running it on the PC

```
make -C source/f256 emulator                      build it, as build/f256
python3 source/scripts/getroms.py                 get the firmware, once
build/f256                                        SuperBASIC
build/f256 -load game.pgz                         start a program
build/f256 -storage . -sd games -load games/rpg-demo.bas     with a directory as its SD card
```

`build/f256 <file>` starts a file from anywhere on the PC, and `-start <file>` one that is on the storage.

`-storage` is the directory that its files are in : the current one, if not given. The options are listed by `build/f256 --help`.

## Programs

`-load` on the PC, "Load a program" in the menu, or `control.py start`. It waits for BASIC to be ready, puts the program in memory and starts it.

| | |
| --- | --- |
| `.pgz`, `.pgx`, `.kup` | Machine code, as the F256's own `/-` and flash start them |
| `.bas` | SuperBASIC, as text. Lines without numbers are given them |

The memory that they are given is as `/-` would leave it, but a program that looks for its own name in what it was started with won't find it. Such a program is best put on an SD card, and started there : `/- game.pgz`.

## SD cards

`dir`, `load`, `save`, `bload` and the rest use the F256's SD card. It can be

- **an image** of a card. The menu makes an empty one, or uses one that you have. `-newsd card.img 64` does it too.
- **a directory** (on the PC only), which the F256 sees as a card with those files. What it saves is put in the directory. Don't change the files in it from the PC while the F256 is running : it has only looked at them once.

## Keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Ctrl and Escape | Reset |
| Ctrl and F12 | Turbo, as fast as it can go, on or off |
| Scroll Lock | Stop, in the debugger. Again : run |

Everything else is the F256's. The Windows key, or Alt, is its Foenix key.

## The menu

The F256 stops while it is open. Up and down move, Left and Right change something, Return does it, and Ctrl-F11 or Escape closes it.

| | |
| --- | --- |
| Reset | As turning it off and on |
| Reset button | The F256's own |
| Load a program | Choose a `.pgz`, `.pgx`, `.kup` or `.bas` |
| Cartridge | An image of one, or none. Its programs are started by name, as `/name` |
| SD card | An image, or on the PC the directory that is shown, or none |
| Make a new card | An empty image. Left and Right choose the size |
| Model | F256K, F256Jr, F256K2 or F256Jr2, **from the next reset**. The last two have 2MB, and twice the speed : [below](#the-f256k2-and-f256jr2) |
| Its clock | As its model's, 6.3MHz or 12.6MHz, **from the next reset** |
| Card inside (K2, Jr2) | An image for the second SD card that those two have |
| Processor | 65C02 or 65C816, from the next reset |
| Expansion socket | Nothing, or 256K of RAM |
| SIDs | 6581 or 8580 |
| Speed | Real, or as fast as it can go |
| Picture | As large as it can be, or 640 x 480 in the middle |
| Player 1 | Which pad is the first |
| Volume, Network, Time zone | |

What is chosen is kept in `f256.cfg`, with the files.

## Joysticks, pads and a mouse

A USB pad is a joystick in the F256's port, with three buttons, and also a SNES pad on its adapter. The first is joystick 0, which most programs use. A mouse is the F256's PS/2 mouse.

## The debugger

| | |
| --- | --- |
| F7, F8 | Step, and step over a call |
| F5 or Escape | Run |
| F9 | A breakpoint at the top line. Again : none |
| 0-9, A-F | The address of the top line. With Shift or Ctrl, the memory's |
| Up, Down | The memory, a screenful back or on |
| F2 | Back to where the CPU is |
| F3, then F4 and F6 | The memory is 64K of the machine's, or an I/O page, and the one before or after |
| F1 | Reset |
| Tab, held | The F256's picture |

Beside the registers are the MMU's and I/O's control (`$00`, `$01`), the LUT in use and its eight slots, the interrupts pending (`INT`), and TinyVicky's control (`MC`) and layers (`LAY`).

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory. [control.md](control.md) has all its commands, as `-h` does.

```
control.py -r screen   the text on the screen
```

## The F256K2 and F256Jr2

These are the "second generation". Choose one from Model in the menu, then Reset. The banner says which it is, and `2x`.

| | |
| --- | --- |
| Memory | 2MB. SuperBASIC uses the first 512K, as on the others. Programs use the rest by the MMU's two extension registers, `$0002` and `$0003` |
| Speed | The CPU has 12.6MHz. Some games may run too quickly : set "Its clock" to 6.3MHz |
| Keyboard | The K2's is its own, which the machine reads for the program. The Jr2's is a PS/2 one, as the Jr's |
| SD cards | The usual one, and another inside. SuperBASIC calls that `drive 1` |

**`drive 1` needs a newer kernel than the firmware release 2025.13 has.** With that release only the first card works.

**On the board, use the 65C02 with them.** A 65C816 at 12.6MHz is more than it can do : `limits.md`.
