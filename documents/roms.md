# ROMs

The F256 needs nine files, and can have 22 more. They aren't in the repository, or built in.

## Where they go

**`/systems/roms/foenix-f256/` on the SD card**, each as a file of its own, with the name it has below. Make the directories, and put them there. There is nothing to build or join.

- If any of the nine is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or fetch them on the PC (below), and send them to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/foenix-f256/` in that. If they aren't there, `build/roms/foenix-f256/`, beside the program, is looked in. That is where `getroms.py` puts them.

## Getting them

They are the F256's own firmware, release 2025.13, from the people who make it : https://github.com/wildbitscomputing/firmware/releases/tag/release-2025.13.1, `f256_firmware_2025.13.zip`. This gets it, checks each file, and puts them in `build/roms/foenix-f256` :

```
python3 source/scripts/getroms.py
```

By hand, take them out of the zip. Those named `sb0` are in its directory `gen1` : they are the same in `gen2`, but for `sb03.bin` and `sb04.bin`, which have the F256K2's and Jr2's names in the banner. **Copy those two as `sb03-gen2.bin` and `sb04-gen2.bin`.** Without them a K2 or Jr2 works, and says that it is a K or Jr.

The sums below were worked out from that download, on 31st December 2026.

## What is needed

| File | Bytes | Needed | What it is | SHA-256 |
| --- | --- | --- | --- | --- |
| `3b.bin` | 8192 | Yes | The kernel (MicroKernel, of 11th October 2025) | `4c555c5a48aec86dc288cf4e556130c36132b830fe665bf987c7ffbde68cf5f5` |
| `3c.bin` | 8192 | Yes | The kernel (MicroKernel, of 11th October 2025) | `cc2f4038c8dc36ed0831d97e2199ee01193a5e00065d6f46d0ab035c60f1ecf1` |
| `3d.bin` | 8192 | Yes | The kernel (MicroKernel, of 11th October 2025) | `1896f22851d4012ad7b6f896c35aac3bf47ba718176531cbbc778e0a0b8ab2b7` |
| `3e.bin` | 8192 | Yes | The kernel (MicroKernel, of 11th October 2025) | `f4df7cb1f7631f5009b5de90c96f182e0b5e0b6350702a8c3f60629986213c81` |
| `3f.bin` | 8192 | Yes | The kernel (MicroKernel, of 11th October 2025) | `5ee2337a5be2b40b721adf00efaf790288127dff278553a8683c51a5adbc3a7a` |
| `sb01.bin` | 8192 | Yes | SuperBASIC 1.1 | `9a7f5146c9ace5fca10efa9586c758e94701df9861f69b3548f56d35995c9740` |
| `sb02.bin` | 8192 | Yes | SuperBASIC 1.1 | `0015960f7d8fd1b45c9a51e9a6fe4b8e9a21054ed7b22257960462fe8a0c1b8a` |
| `sb03.bin` | 8192 | Yes | SuperBASIC 1.1 | `a3484753db986b16777678c94f8353c5c68e7a90e48052c332acec8933833d7c` |
| `sb04.bin` | 8192 | Yes | SuperBASIC 1.1 | `72330d01df37aa63cec219045883f98a2c61621afe6cdc858de002eae7be2a67` |
| `sb03-gen2.bin` | 8192 | No | The same, for the F256K2 and Jr2 | `60b42f48fc1c6277201d7bbf7f89faf039ee4e2568a470a9bd45ec807f9dda2a` |
| `sb04-gen2.bin` | 8192 | No | The same, for the F256K2 and Jr2 | `00f8a21196c72fc68862772cc1987d8b5ec7e951d85e0d564975c29606fab9a7` |
| `xdev.bin` | 8192 | No | xdev, for programs sent from a PC | `0af38cdca4726fda99c7aee13f7989927d9236c84e9e88ebbda7f6f14f9e41e2` |
| `dos.bin` | 8192 | No | DOS | `2173c36e3d5d9511f5df8ec4030a114bf8b62e28afc89561b5c7881a4882010f` |
| `pexec.bin` | 8192 | No | pexec : starts `.pgz`, `.pgx` and `.kup` files (`/-`) | `07e3d633157bc7e97cc6a3f244ec07161ab84231c8665f857ce6df10c06b988b` |
| `fcartld.bin` | 8192 | No | Writes a cartridge | `9c84b5c98fbe7f10347fb9907364c06d3fae352adc6b3fd93994e078e2314573` |
| `help.bin` | 8192 | No | The help viewer | `788207a9b8b8d661f5b0004f7340fae87e4c7d2c50b886643e41f7baf4899d18` |
| `docs_superbasic1.bin` | 8192 | No | Its pages | `db3cc15b53023c82a446ebc172e421bc9ea6d22f08780f5d9f21db825bc3e034` |
| `docs_superbasic2.bin` | 8192 | No | Its pages | `3af0ca02facc7aa980e0e3de300200c323d3b479d020af3d088b30d8abf7a1a7` |
| `docs_superbasic3.bin` | 8192 | No | Its pages | `926e6f5b441e38189405f0cc04f770caa520db5dd6ac3b1da36e941905f76905` |
| `docs_superbasic4.bin` | 8192 | No | Its pages | `900f4631656d147d21e41411df96e5c24ea817ef4448f214511cdb8ca00ee5a6` |
| `wget.bin` | 4191 | No | wget | `167eee5c8a8bdb4f4626db097eeb954183ba99b975567d57a7b61d05576bb1d4` |
| `fm.00` | 8192 | No | f/manager | `8bf0de7bf4f85d850d4a894a0676a624b363baf702cd8d6a9d6475d086c34c5d` |
| `fm.01` | 8192 | No | f/manager | `a82d736d0341411adf6a059a939050a813719b985e2d041a574160a9478b4cb1` |
| `fm.02` | 8192 | No | f/manager | `cc3545288da8fb11c84a9b334d07f0d19e66cb3545ad148ee9e00876dc1e99d9` |
| `fm.03` | 8192 | No | f/manager | `c0f50e438a7204ce34c72adda3cd78c0590cd7a8812194c0a9ec05d9a0b4407f` |
| `fm.04` | 8192 | No | f/manager | `95846cfb64fb48da0ef10fc9d11e84429d1475b849b9f348f757e4d4fbb1fec7` |
| `fm.05` | 8192 | No | f/manager | `ae7512bb3b7e2b98464780d7ad812e5d165795e1fa7f942e66604abd59ea9e9b` |
| `fm.06` | 8192 | No | f/manager | `3c4c4e942bc94701ad3f3dee70eb3342a56871c84c989a500dd077ea260644e8` |
| `fm.07` | 8192 | No | f/manager | `263058ea6ef2660d70f089a2af820891d86d81a7a4ad2af46e04e7ca49e6f748` |
| `mless01.bin` | 8192 | No | The release's `mless` | `64b7f9fff3079102efd63a383c4e1809c74f86b58b5d691399af0888d52af296` |
| `mless02.bin` | 8192 | No | The release's `mless` | `92d928bb0e4e61811486769dbc45ebe39768a1ad21fd27126bb67ddb056ee387` |
| `mless03.bin` | 8192 | No | The release's `mless` | `e1a94a4495293126ab71bfa9172717ba1e2fed9b1036d374e00e3c85bab6a832` |
| `mless04.bin` | 8192 | No | The release's `mless` | `99ded103b5bc148e21070cbeb39d2a3de65e2317bb44ea14c42a929ad42c4952` |

Without those that aren't needed, the kernel and BASIC work, but not the commands that they are.

## May they be published?

| | |
| --- | --- |
| The kernel, f/manager, wget | GPL 3. They may be passed on, but only with their source, or an offer of it |
| SuperBASIC, pexec, help, xdev | MIT |
| DOS | 0BSD |
| The rest | No licence was found, so no |

So none of them is here : they are quick to fetch, and the release has no one licence for them all. **The characters' shapes are built in**, as the real machine has them in its FPGA : they are SuperBASIC's copy, which is MIT (`NOTICE`).

## Checking

```
sha256sum <file>
```
