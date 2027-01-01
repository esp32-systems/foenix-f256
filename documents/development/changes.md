# Changes

What has changed, newest first.

## 1.4, 1st January 2027

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1.3, 1st January 2027

- **On the SD card, everything but the ROMs is in `/software/foenix-f256`**, which was `/foenix-f256`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/foenix-f256`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 1.2, 1st January 2027

- **The F256K2 and F256Jr2**, as two more models : 2MB, a CPU at 12.6MHz, the K2's own keyboard, a second SD card inside, and their banners. `-model k2`, `-core`, `-sd2`, and in the menu. **They need two more files of the firmware** : `getroms.py` gets them, and `roms.md` has their names.

## 1.1, 31st December 2026

- **The board draws many more of the frames** : all of SuperBASIC's, and 40 to 55 of the 60 in the games tried, where it was 22 to 30. A frame can start before the last is finished, lines are drawn straight into the scaler's strips, tiles and bitmaps are read four pixels at a time, and a line the same as the one above is copied. The pictures are exactly as before.
- TinyVicky's registers are only copied for a line if they have changed, which leaves more memory free.
- The owner has listened to the sound on the board.

## 1.0, 31st December 2026

- **`control.py start` puts programs in `/foenix-f256`**, and not at the top of the card.
- **31st December 2026 : games that read the F256K's keyboard the other way round get their keys**. The keys join the rows and columns from either side, as switches do. Match It and Which Rules the Night had no keys before. `f256test.py matrix` tests it.
- **31st December 2026 : the first version**, on the PC. An F256K or F256Jr, with a 65C02 or 65C816 : SuperBASIC, SD cards, programs, tiles, sprites, sound, a menu and a debugger. It has since been run on the board.
