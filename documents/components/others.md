# The rest

`display`, `keyboard`, `hid`, `usb`, `storage`, `sound`, `roms`, `network` and `common` are the other emulators'. `source/runtime` is what stands in for the board on the PC, with SDL3.

- What all the emulators share (the display, USB, storage, network and so on) is a submodule, `source/shared`, from https://github.com/esp32-systems/components. Clone with `--recurse-submodules`, or the build fetches it. A part in `source/components` is used before one that is there.
- `source/f256/main.c` has the options and the main loop, `input.c` the special keys, pads and mouse, `menu.c` the menu, `settings.c` what is kept, and `debug.c` what the debugger shows.
- `via` is the 65C22. An F256K has two, and an F256Jr one.
- `control` answers `scripts/control.py`, by USB or by TCP.
- A new library file goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`. **No two files may have the same name**, even in different parts, or the board's build stops.
