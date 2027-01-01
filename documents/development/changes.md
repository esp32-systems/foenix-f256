# Changes

What has changed, newest first.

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
