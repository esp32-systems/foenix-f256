# Sources

Where the facts in the emulator came from, and what was copied from where. **No code was copied from any source in the first table** : they were read to find out what the machine does.

| Source | What was taken from it |
| --- | --- |
| The F256's reference manual, https://github.com/wildbitscomputing/pjw-hardware-manual at `6272e2d` | Almost all of the registers |
| The MicroKernel's source, https://github.com/wildbitscomputing/MicroKernel at `cd6317b` | The F256K's keyboard, the CPU's speed, how the clock, keyboard, SD card and interrupts are used |
| SuperBASIC's source, https://github.com/wildbitscomputing/superbasic at `1e4bf5c` | How a program is sent to it. **And its `font.bin`, which was copied** : below |
| pexec, https://github.com/wildbitscomputing/pexec at `7959475` | What a program finds when it starts |
| https://github.com/FoenixRetro/Documentation at `d3c0033` | The sorts of program file |
| https://github.com/wildbitscomputing/firmware at `6356aaa` | Which block of the flash each file goes in |
| FoenixIDE, https://github.com/Trinity-11/FoenixIDE (`GPU_Common.cs`, 31st December 2026) | Only that tile maps start a tile on, which its comments call a fault of the FPGA's |
| junior-emulator, https://github.com/FoenixRetro/junior-emulator at `2d8f799` | How a screen of double width is laid out |
| The bouncing balls demo's description, and the program (CC BY-SA 4.0) | Where the beam's row counts from |
| Data sheets : W65C02S, W65C816S, W65C22, bq4802, SN76489, YMF262 | Those chips |

## Code from elsewhere

Everything else is the owner's, or was written for this project. Copied from `/aux/systems` :

| Part | From |
| --- | --- |
| `cpu65c02` and its debugger, `cpu65816`, `via`, `control`, the application, the Makefiles | `commander-x16` at `2bcb415` |
| `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `roms`, `network`, the runtime, the build system, `control.py` | `mc-10` at `b017b8b` |
| `sid` | `commodore-65` at `c6d5025` |

Written for this : `f256`, `tinyvicky`, `opl3`, `sn76489`, and the tests.

Parts that others wrote :

| | |
| --- | --- |
| `components/tinyvicky/src/tinyvicky_font.c` | The F256's characters, from SuperBASIC at `1e4bf5c`, `source/common/generated/font.bin` : MIT |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 (`LICENSE.lt8912b`) |
| `source/shared/systems/common/src/font.c` | The debugger's and menu's font, from the Neo6502 firmware, MIT |
| `source/shared/systems/storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

The tests of the CPUs are downloaded, and not kept : `tests.md`. The firmware isn't here : `../roms.md`.

## The licence

**MIT** (`LICENSE`), with the parts by others in `NOTICE`.
