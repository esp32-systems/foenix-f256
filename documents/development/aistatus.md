# Status, for an AI picking this up

Started and first working on 31st December 2026. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

**`/aux/systems/common/reference.md` is the standard** for all of these emulators : layout, build, comments, documents, and how the work is done. Follow it. What is outstanding is in `../todo.md`.

## What it is

An emulator of the Foenix F256K, and the F256Jr as an option : a 65C02 (or 65C816) at 6.29MHz, an MMU with 512K of RAM and 512K of flash, TinyVicky, an interrupt controller, timers, DMA, two SIDs, two PSGs, an OPL3, and an SD card. It is for a PC with SDL3 and, from the same code, the Olimex ESP32-P4-PC. Only the hardware layer differs.

## Where it is now

- **It works on the PC** : the kernel, SuperBASIC, cards, and the programs in `../validation.md`. Every test in `tests.md` passes.
- **It compiles for the board, and has not been run there.** The Windows version starts SuperBASIC in Wine, and has not been tried on Windows. The owner hasn't said that the board may be used for it.
- It is a local git repository. There is nothing on GitHub, and nothing was released : the owner hasn't asked for it yet.
- `/aux/systems/status.md`, `testall.txt`, `board.md` and `roms` don't mention it yet.

## Traps

- **`control.py` uses the board's port if it isn't told another.** With the PC's emulator always give `-r`, or `--port tcp:localhost:<port>`.
- The control link ends after 10 seconds with no command.
- The font isn't in the firmware : the FPGA has it. If the text is only coloured boxes, it isn't there.
- **Tile maps start a tile on**, and the beam's row isn't the line interrupt's line. Both are from what programs need, not the manual : `hardware.md`.
- Port A of the first 6522 reads its pins even when they are outputs. The kernel reads the second joystick so.
- The F256Jr's keyboard isn't started by the kernel for 86 frames. Keys before that are lost.
- `new` in SuperBASIC asks first if there is a program. A test that types it has to answer.
- No two C files may have the same name, or the board's build stops.
- Release 2025.13's `gen2` files are for the K2 and Jr2. This needs `gen1`.
- `f256test.py`'s model of the picture is by the same author as the C.

## Working rules

- Commit at the end of each stage, with one plain sentence saying what is now true.
- **Code is copied only from the owner's other projects**, and listed in `sources.md`. Other emulators may be read for facts, also listed there.
- **Never commit the firmware, or games.** `getroms.py` gets the one, into `build`.
- **Don't use the board unless the owner says so.**
- Where sources disagree, the kernel's source is first, as it runs on real ones, then what released programs need, then the manual.
- If something the user can see changes, change its document in the same commit.
