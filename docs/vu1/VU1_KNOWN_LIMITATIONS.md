# VU1 known limitations

*Version: `master` (`fed3860`), published, unless a section says otherwise.*

## Accuracy

- **The reference is an interpreter, not a console.** "0 differences" means equal to PS2Recomp's VU1 interpreter at the
  pinned revision, with this project's patches.
- **Rare floating-point cases were not checked on hardware.** Extreme exponents, denormals and the exact timing of
  delayed flags follow the interpreter's model.
- **VU1 is synchronous.** It never overlaps the EE. A game that depends on VU1 still running while the EE continues
  would behave differently.

## Coverage

| Not covered | Consequence |
|---|---|
| `MSCNT` entries `0x21c8`, `0x2668` and `0x26b0` | Interpreted. They need `OPMULA`, `OPMSUB` and `FMAND` in the generator |
| Entries never observed | Interpreted, reported as `noProgram` |
| Any other microcode image | Interpreted, because the image hash does not match |
| Any other ELF, region or revision | `make_vu1c.py` refuses to generate |

An interpreted call has a second cost: an `MSCNT` that follows it cannot run compiled (`chainBlocked`).

Validation in game covers the office and one castle cinematic. Menus, movies, other rooms and later missions have not
been verified call by call.

## Build

- **MSVC x64 only.** The exact-flag helpers require `long double` to be binary64, and a `static_assert` enforces it.
  GCC and Clang on x86-64 Linux use a different format.
- **Undocumented compiler option.** Without `/d2OptimizeHugeFunctions` the compiled code can be slower than before.
- **Heavy compilation.** The object took 45 s by default and 63–84 s with `--fast-flags`
  ([PERF_012C](../../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md)).

### Floating-point options

The proofs and tests assume precise floating point, no fused multiply-add and round-toward-zero. When
`CMAKE_BUILD_TYPE` is `Release` or `RelWithDebInfo`, PS2Recomp's CMake enables a mode that adds `/fp:fast` and
`/arch:AVX2` to the whole game executable in Release, including the generated VU1 file. That would invalidate the
equivalence argument.

The documented build uses the Visual Studio generator, which does not set `CMAKE_BUILD_TYPE`, so it is not affected.
**Do not validate or publish results from a single-configuration Release build (such as Ninja) without checking the
flags of `recomp/vu1c/*.cpp`.**

NOT DEMONSTRATED: that such a build actually gives wrong results; it was not tested. A pragma in the generated file
would prevent the problem. It is proposed, not implemented.

## Runtime

- Compiled programs are **opt-in**. Without `PS2X_VU1_NATIVE=native`, the interpreter runs.
- `verify` runs every call twice and is slow by design.
- With the software GS, the rasterised image can differ slightly between the interpreted and compiled routes, because
  packets are drawn under a different host rounding mode.

## Performance

- VU1 is still one of the largest costs. At commit `a635f7b` it took about 52–93 ms per field in 3D scenes, against
  the 20 ms available per PAL field ([PERFORMANCE.md](../PERFORMANCE.md#where-the-time-goes)).
- `--fast-flags` has not been measured with the software GS of `master`.
- **There is no controlled VU1 benchmark after patch 47** (local, unpublished), which changes scene content.
<!-- AFTER PATCH 44-47: remove "(local, unpublished)". -->

## Experimental work

*Version: local, not published.*

- The combination of the R5 GPU GS and `--fast-flags` exists only locally, although the option itself is in `master`.
- The SIMD generator is a prototype outside the repository. Its results come from two scenes on one machine.

## Maintenance

The generator copies the timing and the edge cases of the pinned interpreter, for example how writes to
`vf0` are handled. Upstream PS2Recomp has since changed some of them. When the pinned
revision is updated, the generator must be reviewed and the complete [validation](VU1_VALIDATION.md) repeated.
