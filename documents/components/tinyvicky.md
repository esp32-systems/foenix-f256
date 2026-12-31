# TinyVicky

`source/components/tinyvicky`. It knows nothing of the machine : that gives it memory, and is told of what it needs (`TVVideoWrite()`).

| File | Is |
| --- | --- |
| `tinyvicky_registers.c` | Registers, and the four pages of I/O memory, as the CPU sees them |
| `tinyvicky_draw.c` | A line of the picture |
| `tinyvicky_font.c` | The characters it starts with, from SuperBASIC's source |

- **What a line is made from is in one structure**, `TVDISPLAY`, that is copied for each line. So a program can change registers as the picture is drawn, and on the board core 1 can draw a little behind the CPU.
- **Colours and sprites are too large for that**. Each write to them is queued instead, between the lines that it came between.
- **Colours are 24 bits** all the way to the display, as the F256's are.
- Graphics are 320 across. A line of them is made once, and used for both of the display's two, unless something changed.
- Sprites are looked for from the last to the first, so that the lowest number is left in front, and then its layer decides what is in front of it.
- Tile maps start one tile on from what the registers say, and don't go round : `../development/hardware.md` says why.
