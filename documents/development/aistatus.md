# Status, for an AI picking this up

Started and first working on 31st December 2026. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

**`/aux/systems/common/reference.md` is the standard** for all of these emulators : layout, build, comments, documents, and how the work is done. Follow it. What is outstanding is in `../todo.md`.

## What it is

An emulator of the Foenix F256K, with the F256Jr, F256K2 and F256Jr2 as options : a 65C02 (or 65C816) at 6.29MHz, an MMU with 512K of RAM and 512K of flash, TinyVicky, an interrupt controller, timers, DMA, two SIDs, two PSGs, an OPL3, and an SD card. It is for a PC with SDL3 and, from the same code, the Olimex ESP32-P4-PC. Only the hardware layer differs.

## Where it is now

- **It works on the PC** : the kernel, SuperBASIC, cards, and the programs in `../validation.md`. Every test in `tests.md` passes.
- **It works on the board**, at full speed, with both processors and both models. Not every frame is drawn : `../limits.md`. The Windows version is started by GitHub on Windows, and was run in Wine here.
- **It is at https://github.com/esp32-systems/foenix-f256**, public since 31st December 2026 : `github.md`.
- What the owner has decided : the K2 and Jr2 are options, there is to be no IEC drive, and the firmware isn't built in.

## Traps

- **`control.py` uses the board's port if it isn't told another.** With the PC's emulator always give `-r`, or `--port tcp:localhost:<port>`.
- The control link ends after 10 seconds with no command.
- The font isn't in the firmware : the FPGA has it. If the text is only coloured boxes, it isn't there.
- **Tile maps start a tile on**, and the beam's row isn't the line interrupt's line. Both are from what programs need, not the manual : `hardware.md`.
- Port A of the first 6522 reads its pins even when they are outputs. The kernel reads the second joystick so.
- The F256Jr's keyboard isn't started by the kernel for 86 frames. Keys before that are lost.
- `new` in SuperBASIC asks first if there is a program. A test that types it has to answer.
- No two C files may have the same name, or the board's build stops.
- Release 2025.13's `gen2` has two files that `gen1` hasn't, for the K2's and Jr2's banner. `F256LoadSecondFlash()` keeps both.
- A card in the second socket was tried with the MicroKernel at `cd6317b`, built here and put in with `-flash 3b`. The release's kernel doesn't know of it.
- `f256test.py`'s model of the picture is by the same author as the C.

## Working rules

- Commit at the end of each stage, with one plain sentence saying what is now true.
- **Code is copied only from the owner's other projects**, and listed in `sources.md`. Other emulators may be read for facts, also listed there.
- **Never commit the firmware, or games.** `getroms.py` gets the one, into `build`.
- **Don't use the board unless the owner says so**, and read `/aux/systems/board.md` first.
- Where sources disagree, the kernel's source is first, as it runs on real ones, then what released programs need, then the manual.
- If something the user can see changes, change its document in the same commit.
