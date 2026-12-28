# Differential fuzzer

Runs random VU1 calls through PS2Recomp's interpreter and through one generated unit, and compares the whole
`VU1State`, data memory, PATH1 packets, cycles and MXCSR. It links the three interpreter sources and one unit; no
runtime library, capture or game file is needed other than the image rebuilt from your own ELF.

From the repository root, in an x64 Visual Studio command prompt (`cmd`), with the patches applied to
`vendor/PS2Recomp`:

```
python tools/vu1_replay/fast/make_vu1_fast.py
python tools/vu1_replay/fast/make_vu1_fast.py --dump-images build/vu1fuzz
set RT=vendor/PS2Recomp
set OPT=/nologo /std:c++20 /O2 /EHsc /MD /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /d2OptimizeHugeFunctions
set INC=/I%RT%/ps2xRuntime/include /I%RT%/ps2xRuntime/src/lib /I%RT%/ps2xIOP/include
set VU=%RT%/ps2xRuntime/src/lib/vu
set O=build/vu1fuzz
cl %OPT% %INC% /c /Fo:%O%/ %VU%/ps2_vu1_core.cpp %VU%/ps2_vu1_upper.cpp %VU%/ps2_vu1_lower.cpp
cl %OPT% %INC% /c /Fo:%O%/ tools/vu1_replay/fast/fuzz/fuzz.cpp
cl %OPT% %INC% /arch:AVX2 /c /Fo:%O%/unit.obj recomp/vu1c/vu1c_a0dbee2aeac4dafa_fast.cpp
cl /nologo /Fe:%O%/fuzz.exe %O%/fuzz.obj %O%/unit.obj %O%/ps2_vu1_core.obj %O%/ps2_vu1_upper.obj %O%/ps2_vu1_lower.obj
build\vu1fuzz\fuzz.exe build/vu1fuzz/a0dbee2aeac4dafa.bin --seconds 30 --seed 1
```

Link one unit at a time and pass the image with the same hash. Exit code: 0 no differences, 1 differences (or MXCSR
changed), 2 usage or input error.

- `--seed n`, `--seconds s`, `--iterations n`: which inputs and how many. `--only n` repeats one iteration.
- `--directed 1|2|3`: ordinary values with one unusual condition each; see `directed()` in `fuzz.cpp`.
- `--samples file`: optional `samples.bin` captures of the offline bench, used as extra starting states.

`equal` counts the calls that were really compared. `budget`, `fault` and `other` are calls the compiled program
refused, which the runtime hands to the interpreter. `refused_within_budget` counts calls refused for budget although
the interpreter finished: allowed, and only expected very close to the limit.
