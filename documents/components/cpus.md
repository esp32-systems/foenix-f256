# The processors

| | |
| --- | --- |
| `cpu65c02` | The 65C02, with `BBR`, `BBS`, `RMB`, `SMB`, `WAI` and `STP`. Its `debugger` is for both |
| `cpu65816` | The 65C816 |

Both are a header, `c02_execute.h` and `c816_execute.h`, that `f256_memory.c` includes after saying how memory is read. So the memory map is built into them.

- **Decimal subtraction is right for digits over 9 as well** (31st December 2026) : the published tests found it. The other projects' copies of `cpu65c02` have it too, since the same day. No ordinary program needs it.
- `$5C` takes 8 cycles, as the data sheet says. Those tests have 4.
- `make`, in each one's `test`, runs the published tests of every opcode : `../development/tests.md`.
- The debugger's lines about the machine, and the names of its pages of memory, come from `source/f256/debug.c`.
