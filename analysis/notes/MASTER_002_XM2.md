# MASTER_002 — XM2: experimental branch note

*27–28 December 2026. ELF `SLES_503.58`, SHA-256 `d0753a6b…`, entry `0x00100008`, CRC32 `77654AD2`.*

Player-facing results are in `docs/MASTER_002.md` of the documentation branch. This note records the technical evidence of the patches of this branch.

| Patch | Fact | Inference or hypothesis | Not checked |
|---|---|---|---|
| 48, memory copy | With the unfavourable alignment forced: 55.0 fields/s without the patch and 83.2 with it; 79.8 and 84.7 with a normal one | The slow starts seen without forcing it (about 2 of 160) had this cause; their addresses were not recorded | Other processors |
| 49, lookup by region | The Mission 1 interior loads modules that the 16 KiB hash did not recognise: 1.5 fields/s. With the patch and the new units, no call was interpreted up to the last summary of a 1,195 s run | — | Modules of later areas in the game |
| 50, DMA chains; 51, `UNPACK` | Equal results in 520,000 random cases, 290,304 systematic ones, 103 edge cases and 13 real lists; 7.4 to 11.6 ms less per field in five scenes | — | Combat and movies; project unit tests for them do not exist |
| 52, window refresh rate | At 60, about 16 % of the images last more than 30 ms; at 240, almost none | — | The monitor itself |
| 12 frame contexts | Waiting for the GPU falls from 2.41 to 0.14 ms (office) and from 3.50 to 0.14 ms (castle entrance); 23,551 image comparisons, none different | — | Vulkan validation layers |

**In-game verification.** 767,868 VU1 calls compared with the interpreter, one field in 60: 0 different. Packets and images of 51,349 fields equal to those of the build that runs the interpreter as reference. One
difference at tick 15180 is the interpreter's cycle counter, which had wrapped below zero.

**Refuted or corrected during the work**

- A first comparison gave a ×65 gain for the VU1 code. It used an object built without `/d2OptimizeHugeFunctions` and is not valid.
- A separate thread for VU1 was considered. The prototype queue cost about 2.5 ms per field, more than the new VU1 code takes: not pursued.
- One version with both variants of each block in a single function took more than nine minutes to compile, and an all-or-nothing version fell back in 92 % of the calls. Both were dropped.

**Limits.** One machine, one long run. The reference is our interpreter, not a console.
