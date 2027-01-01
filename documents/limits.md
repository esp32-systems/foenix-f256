# Limits, and what was measured

## Not done

- **The F256K2's and Jr2's other cores** : the flat memory map, the 6809 and the 68000. Theirs here is the MMU core, which SuperBASIC is for.
- **The K2's LCD, its DDR3 memory, MP3 player (VS1053b) and MIDI chip (SAM2695)**. What is sent to the LCD isn't shown, and nothing says where the others are. Its second flash is empty.
- **The Jr2's SysRq key**, which starts the kernel's monitor.
- **The IEC bus** (Commodore's disk drives). Its registers can be read and written, with nothing on the bus. `drive 1` and above find no drive.
- **Writing the flash.** The flash can only be read, so programs that install others in it don't work. `-flash <block> <file>` puts something there when it starts.
- **The network**, by a module in the F256's serial port. The serial port itself is there, and can be a real one of the PC's (`-uart`).
- **The F256K's lights**, and the sound chip's (WM8776) volumes and inputs. What is written to them does nothing.
- **The bank in a 65C816's address.** It is left out, as in the first FPGA : all of its accesses are in the 64K that the MMU gives.
- **The border's horizontal shift** (`$D004`, bits 4 to 6). The manual isn't clear what it moves.

## On the board, not every frame is drawn

The F256 itself runs at its real speed, but where there is a lot to draw, the board leaves out some of its 60 frames a second. The PC draws them all.

| | Drawn, of 60 | In version 1.0 |
| --- | --- | --- |
| SuperBASIC | 60 | 45 |
| `balls.pgz` | 55 | 30 |
| Match It | 46 | 22 |
| Which Rules the Night | 40 | 30 |

## Written, but not tried

The F256Jr's buzzer, the mouse pointer moved by the hardware itself (`$D6E0` bit 1), a real serial port (`-uart`), and real USB pads. The pads' registers were tested by the control link.

## Where it may be different

Where nothing says what the hardware does, `development/hardware.md` says **guess**. Those that a program might notice :

- **The beam's row** (`$D01A` read) is 35 at the top of the picture. That is worked out from one demo.
- **How loud each sound chip is**, next to the others. The PSGs, SIDs and OPL3 are mixed as they come from each chip's emulation. The real board has a mixer for it, and its settings aren't given.
- **DMA takes the time that is in the designer's notes** : it only works in the vertical blank, and the CPU waits. A real one may be a little quicker or slower.
- **Any number of sprites on a line.** The manual gives no limit.
- **Changes in the middle of a line** are seen from the next one.
- **The random numbers** are not the same ones as the real machine's.
- A text screen of double width has 40 characters in each row of the memory, not 80.

## The SD card as a directory

The F256 sees a FAT32 card made from the files, when it is put in. Files changed by the PC after that aren't seen. A file of more than 64MB is left out, and so is what comes after 512MB altogether, or is more than 8 directories deep.

## Speeds

| | On this PC (31st December 2026) |
| --- | --- |
| A BASIC program that never waits, 65C02 | 55 times real speed, `-speed 0`, with no window |
| The same, 65C816 | 34 times |

| On the board (31st December 2026) | Of its first core, at real speed | Flat out |
| --- | --- | --- |
| SuperBASIC, 65C02 | 44% | 2.3 times real speed, 14.5MHz |
| SuperBASIC, 65C816 | 64% | 1.6 times, 9.9MHz |
| `balls.pgz` | | 2.2 times |
| Match It | | 2.3 times |
| Which Rules the Night | 65% | 1.55 times |

| The F256K2, with its CPU at 12.6MHz (1st January 2027) | Flat out | Drawn, of 60 |
| --- | --- | --- |
| SuperBASIC, 65C02 | 1.24 times real speed, and 1.6 when a program runs | 60 |
| Match It | 1.45 times | 44 |
| Which Rules the Night | 1.55 times | 47 |
| SuperBASIC, **65C816** | **0.85 times : it can't keep up** | 28 |

The second core has the picture, the sound and the USB, and about half of it is free in SuperBASIC. 130K or so of the internal memory is free.
