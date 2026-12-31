# The sound chips

| | |
| --- | --- |
| `sid` | Two 6581s or 8580s. From the Commodore 65 emulator. The F256's are at 1.022714MHz |
| `sn76489` | One PSG : three tones and noise, at 3.579545MHz. There are two of these |
| `opl3` | The YMF262 of the F256K : 36 operators, in two or four together, eight shapes of wave, drums, vibrato and tremolo. Written for this from what is published of the chip |

A write is queued with the time that it was made, and `f256_sound.c` does it at that moment of the sound. So a change is heard where it should be, however unevenly the frames are run.

`-wav` records what the machine makes, not what is played : exactly 48,000 samples for each of its seconds, whatever speed it runs at. The tests use that.
