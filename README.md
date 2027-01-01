# Foenix F256 emulator

An emulator of the [Foenix F256K, F256Jr, F256K2 and F256Jr2](https://c256foenix.com/), by Stefany Allaire, for a PC, and for the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card). Both are the same code. It is in C, with Python scripts. It runs at full speed on the board.

It has a 65C02 or 65C816 at 6.29MHz, or 12.59MHz in the K2 and Jr2, 512K of RAM (2MB in those two) and 512K of flash behind the MMU, TinyVicky (text, bitmaps, tile maps, sprites, 24 bit colours, line interrupts), DMA, two SIDs, two PSGs and an OPL3, joysticks, a mouse, SD cards and cartridges.

| Start with | |
| --- | --- |
| `documents/usage.md` | Building it, running it, and its menu |
| `documents/roms.md` | The firmware it needs, and where to get it |
| `documents/limits.md` | What isn't done, and what may be different from a real one |
| `documents/todo.md` | What is still to be done |
| `documents/enhancements.md` | What it has that a real one doesn't |
| `documents/validation.md` | Programs that have been run |
| `documents/development/hardware.md` | The F256's hardware |
| `documents/development/sources.md` | Where facts and code are from |
| `documents/components` | Each part of the emulator |
| `documents/development/tests.md` | The scripts, and the tests |
| `documents/development/changes.md`, `plans.md`, `aistatus.md` | What is done, and for whoever works on it next |

The F256's firmware isn't here : `documents/roms.md` says where to get it, and where it goes.
