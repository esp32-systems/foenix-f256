# Programs that were run successfully

Every program from outside that was run on the emulator and worked, with how that was judged. All on the PC, on 31st December 2026, and none is in the repository.

| Program | What it is | Result |
| --- | --- | --- |
| The MicroKernel and SuperBASIC, firmware 2025.13 | What it starts with | The right banner, colours and characters. Typed lines, programs, loading, saving and `dir` work, on both models and both processors |
| `balls.pgz` | A demo : 280 balls from 44 sprites, moved by line interrupts | As its author's picture of it. It needs the beam's row and line interrupts to be right |
| `matchit0825-vcf.pgz` (Match It) | A game : tile maps, sprites, SID music | Its title is right, and a game starts by joystick, and its pieces move. The top row is black but for an "R" : whether a real one has that isn't known |
| `wrtn0825-vcf.pgz` (Which Rules the Night) | A game's demo : small tiles, text of double size, sprites | Its title and menu are right. It wasn't played |
| `rpg-demo.bas` | SuperBASIC : two tile maps, sprites, seven files from the SD card | Its map and people are right |
| `JrWordl.bas` | SuperBASIC : a word game | As far as asking for the word |
| `mandel.bas` | SuperBASIC : the Mandelbrot set | Its first 50 lines or so are right. It is slow, and wasn't left to finish |
| `piano.bas` | SuperBASIC : a piano | It starts, and says which keys to press. It wasn't played |

`development/tests.md` has the tests of the processors, and those made for this.
