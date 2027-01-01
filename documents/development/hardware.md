# The hardware

What is known of the real F256, and where from. **M** is Peter Weingartner's reference manual (Wildbits' `pjw-hardware-manual`), **K** the MicroKernel's source, which runs on real ones, **D** Foenix Retro's own documentation, and **J** the notes in the manual's repository by the machine's designer. Where nothing says, what is done here is marked **guess**.

## Clocks

| | | |
| --- | --- | --- |
| Dots | 25.175MHz | M |
| CPU | 6.29375MHz, a quarter of it | K (`cpu.asm` : 6.3MHz) |
| 60Hz | 640 x 480 : 800 dots by 525 lines, so 200 cycles a line and 105,000 a frame | M says 640 x 480 at 60Hz with those dots ; the totals are VGA's |
| 70Hz | 640 x 400 : 800 by 449, so 89,800 cycles a frame | The same |
| PSG | 3.579545MHz | M |
| SID | 1.022714MHz | M |
| OPL3 | 14.31818MHz | The chip's |

## Memory

| | | |
| --- | --- | --- |
| Physical | RAM `$000000`, flash `$080000`, expansion `$100000` to `$13FFFF` | M |
| CPU | Eight slots of 8K. `$0000` is the MMU's control, `$0001` the I/O's, and `$0008` to `$000F` the LUT being edited, if bit 7 of `$0000` is on | M |
| `$C000` | I/O, unless bit 2 of `$0001` is on. Bits 0 and 1 are its page | M |
| Turned on | Every LUT is RAM 0 to 7, but the last slot is flash block `$7F` | M |
| Reset button | The LUTs stay as they are | M |
| Reset, and `$0000` | It goes to 0, so LUT 0 is used, and `$0001` too | **guess** : the kernel needs its own block in slot 7 |

## Interrupts

Three groups of 8 at `$D660`, with pending, polarity, edge and mask. Pending is set whether it is masked or not, and writing a 1 clears it (M). The kernel sets edge for all and leaves polarity as it was (K), so a device here is taken to be sending a pulse, whichever polarity is set. With edge off it stays pending as long as the device asks (**guess** for groups 0 and 1).

## The picture

| | | |
| --- | --- | --- |
| Lines | The line interrupt counts from the top of the picture, 480 lines (or 400), and graphics are 2 of them each | M |
| The beam's row | It counts from the sync, so the top of the picture is row 35 (37 at 70Hz) | **guess**, from the community's bouncing balls demo : it waits for row 524, takes 5 lines, and only then asks for an interrupt at line 0, which still has to come in that frame. M doesn't say. The 35 is VGA's |
| Text | Shifted by the border, so that the first character is still seen | M |
| Doubled | A row of the matrix is then 40 characters across, not 80 | M is not clear. The owner's `junior-emulator` does it |
| Order | Sprites 0, layer 0, sprites 1, layer 1, sprites 2, layer 2, sprites 3, from the front | M |
| Two sprites | The lower number is in front, whatever their layers | M |
| Sprites' place | 32 is the screen's edge | M |
| Colour 0 | Clear, in all of them | M |
| Text over graphics | Its background is clear, or with FON_OVLY only its colour 0 is | M |
| The cursor's colour | From the colour matrix | M. `$D013` is a register for it in K's names, but M says it has none |
| Tile maps | They start a tile to the right of what M says : a map with no scroll shows its entry 1 first. A row that is too short goes on into the next one, not back to its start | Two released games (Match It, with 16 pixel tiles, and Which Rules the Night, with 8) are only right like that, and the RPG demo's maps have an extra entry at the end. FoenixIDE's notes call it a fault of the FPGA's |
| The mouse pointer | 16 x 16 greys at `$CC00`, over everything, with 0 clear. Registers at `$D6E0` | M. Its being over the border, and 0 being clear, are **guess** |
| A bitmap's stride | Always 320 | M |

## DMA

The CPU is stopped while it works, and it only works in the vertical blank (J) : about 45K copied or 136K filled in each. M says only to wait for the busy bit. That is how it is here : 16 bytes copied, or 48 filled, in 3 cycles.

## The F256K's keyboard

The second 6522, at `$DB00` : port A drives a column low, and port B reads it. Two keys' rows are on bit 7 of the first 6522's port B. The table is in K (`kbd_f256k.asm`).

## SD card

SPI at `$DD00` (control : bit 0 selects, bit 7 is busy) and `$DD01` (data). M. `$D6A0` bits 5 and 6 are card detect and write protect in M ; K's comments put them a bit higher, and it doesn't use them.

## Program files

`.pgz`, `.pgx` and `.kup` are described in D (`programming-file-formats.md`).

## The F256K2 and F256Jr2

From the MicroKernel's source (K), at `cd6317b`. The manual doesn't have them, and the wiki couldn't be read. Their FPGA can have one of several "cores". **This is the MMU core**, which the firmware is for. The others (a flat map for the 65C816, a 6809, a 68000) are other machines.

| | | From |
| --- | --- | --- |
| `$D6A7` | `$11` is a K2, `$22` a Jr2. **Bit 7 is set if the CPU has twice the clock**, 12.5875MHz | K (`jr.asm`, `cpu.asm`) |
| `$0002`, `$0003` | While a LUT is being edited, two bits for each of its slots : bits 0 and 1 of `$0002` are slot 0's, and of `$0003` slot 4's. They are which 512K of the RAM a block of 0 to `$3F` is in. Blocks of `$40` up aren't changed | K (`jr.asm`, and `tests/kernel_test_support.py`) |
| | A reset button's press leaves them as they are | **Guess**, as the LUTs |
| | DMA, and pictures, can be anywhere in the 2MB | **Guess** |
| `$DD20`, `$DD21` | The second SD card, like `$DD00`. Nothing says whether a card is in it, and it has no interrupt | K (`fat32.asm`) |
| `$DD40` to `$DD44` | The LCD in the K2's case, an ST7789. Bytes of commands, data and dots, and a reset and backlight | K (`k2_lcd.asm`) |
| `$DD60` to `$DD68` | A second flash, by SPI, with a 2K queue. It has the machine's name, its banner and the LCD's picture | K (`spi_flash.asm`, `k2jr2_spi_flash.asm`) |
| `$DDC0` to `$DDC3` | The K2's optical keyboard : a queue of 16 bytes for each time that it was read | K (`kbd_f256k2.asm`) |
| | That is when a key changes | **Guess** |
| `$DDC1` bit 7 | Set if it has a mechanical keyboard, on a 6522 as the F256K's. Here it is always 0 | K (`keyboard.asm`) |
| `$D6B6` bit 7 | The Jr2's SysRq key has asked for an NMI. Not done | K (`jr.asm`) |

The 6522s have the CPU's clock, so they count twice as fast in a 2x core (**guess**). Timer 0 counts the picture's dots, whatever the CPU has.
