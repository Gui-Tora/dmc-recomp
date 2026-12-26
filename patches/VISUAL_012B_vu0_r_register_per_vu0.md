# VISUAL_012B_vu0_r_register_per_vu0.patch — parche 47 (registro R de la VU0: semántica real, un R por VU0)

**Estado:** identificador histórico **47**, entrada 46 de `patches[]` en `upstream.lock.json` (el identificador 43
está reservado para un parche experimental que no forma parte de `master`). Nota permanente:
`analysis/notes/VISUAL_012B_VU0_R_REGISTER.md`.

| Campo | Valor |
|---|---|
| Upstream fijado | `14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7` |
| Base (parches 1–42 y 44–46) | `c0fe8e9ead8a6c9c6808abe121ad5e1177fe9725` |
| `patched_commit` con este parche | `35ecedab729da56b1625aef4a074ea8f89dd61ba` (árbol `f5850d73f147fa8957b01a2acca20d5a0a37b691`) |
| SHA-256 | `e3939af7bfb476c016475e3087ff71ba1a1253ea25d3026b4390e409d2ff3adf` |
| Archivos | 8: 3 del recompilador, 2 del runtime, 3 de pruebas (1 cabecera nueva de pruebas) |
| ELF | `SLES_503.58`, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008` |
| Código generado afectado | 5 funciones: `Seed_set`, `Rand_set1_1`, `Rand_set0_1`, `Rand_set_sp1_1`, `Rand_set_sp0_1` |

## Problema

**Síntoma (Devil May Cry):** en las escenas con partículas faltan el fuego, el humo y las chispas, o salen mal. Ejemplos:
la explosión de la moto, las llamas detrás de Trish, el polvo de la puerta del castillo y el resplandor naranja del
suelo de la oficina. Toda la aleatoriedad del juego pasa por estas 5 funciones (llamadas estáticas en el ELF, VISUAL_012B):

| Función | `JAL` |
|---|---|
| `Seed_set` | 2 |
| `Rand_set1_1` | 1 573 |
| `Rand_set0_1` | 443 |
| `Rand_set_sp1_1` | 2 329 |
| `Rand_set_sp0_1` | 719 |
| **Total `Rand_set*`** | **5 064** |
| **Total con `Seed_set`** | **5 066** |

Los 5 066 `JAL` salen de 1 597 funciones llamadoras.

**Causa:** el traductor del vendor no implementaba el registro R de la VU0.
- `VRNEXT` avanzaba un xorshift inventado de 4 palabras y **nunca escribía `ft`**. Por eso `vrnext.x vf5,R` dejaba en
  `vf5.x` lo que hubiera de antes y `Rand_set*` devolvía basura, a menudo fuera de rango o no finita.
- `VRINIT` sembraba ese xorshift con un LCG inventado.
- R vivía en `R5900Context::vu0_r`, un valor por contexto EE. En el hardware hay un único R por VU0, compartido por
  todos los hilos: el kernel EE nunca lo guarda ni lo restaura (VISUAL_012B1).

## Cambio

**Recompilador** (`vu_translation_helpers.cpp`, `vu_translator.cpp`, `r5900_decoder.cpp`):
- R es un LFSR de 23 bits (x^23 + x^5 + 1) en la mantisa de un float de [1, 2): `R = 0x3F800000 | 23 bits`.
- `VRNEXT`: R avanza un paso (desplazamiento a la izquierda; el bit 0 nuevo es bit 4 XOR bit 22). Después R se
  escribe en los campos `dest` de `ft`. R avanza también con `ft = vf0` o con máscara vacía; `vf0` nunca se escribe.
- `VRGET`: R en los campos `dest` de `ft`, sin avanzar.
- `VRINIT` / `VRXOR` / `CTC2 R`: 23 bits (de `fs.fsf`, de `R XOR fs.fsf` o del GPR) con el exponente de 1.0.
- `CFC2 R`: devuelve el R completo, igual que `VRGET`.
- Todo lo anterior usa `runtime->vu0().state().r`. El LFSR se emite en línea, así que no cambia ninguna cabecera
  incluida por el código generado (`ps2_runtime_macros.h`, `ps2_runtime.h`, `ps2_vu1.h` intactas).
- El decodificador marca que `VRNEXT` escribe un registro VF (como la PR #469). Nadie lee ese indicador al generar
  código.

**Runtime** (`ps2_runtime.cpp`):
- Las copias entre un contexto EE y el estado de la VU0 (`copyVu0ContextToState` / `copyVu0StateToContext`) ya no
  importan ni exportan R.
- `executeVU0Microprogram` conserva R a través del `reset()` del intérprete; antes `reset()` lo devolvía al estado 0.
- `seedVu0IdleSuccess` ya no escribe R.
- `R5900Context::vu0_r` sigue en la estructura y en el formato CORE del checkpoint, pero ya no se usa.
- El scheduler no se toca. Todo el código EE invitado corre en el hilo ejecutor (`EeScheduler::assertExecutor`) y el
  modo micro de la VU0 se ejecuta en línea desde él, así que un único campo sin bloqueos es seguro.

**Checkpoint** (`checkpoint_sections.cpp`):
- R viaja, como antes, en el estado de la VU0 de la sección CORE (`writeVu1State(m_vu0)`). No cambia el formato, la
  versión de la sección ni la identidad de compatibilidad.
- Al cargar, si R tiene la mantisa a 0 (punto fijo del LFSR), se imprime un aviso `[CKPT:LOAD] VU0 R=0x3F800000 is
  the LFSR fixed point ...`. El valor **nunca** se reconstruye ni se sustituye en silencio.

**Compatibilidad de checkpoints:**
- Los checkpoints nuevos (runtime con el 47) conservan R en el estado CORE; guardar y restaurar es transparente
  (12 secciones idénticas byte a byte entre la ejecución restaurada y la continua).
- Los checkpoints históricos, anteriores al 47, pueden carecer del estado aleatorio real de la ejecución original: el
  runtime de entonces nunca calculó R por VU0.
- La mantisa cero también es **legítima** durante la inicialización: antes de `Game_init`, R vale `0x3F800000` en el
  original (savestates de PCSX2) y en el checkpoint del menú principal.
- Por tanto, el aviso de punto fijo describe una condición; **no demuestra** por sí mismo que un checkpoint sea
  histórico ni inválido.
- Una ejecución que parta de una semilla reconstruida (por ejemplo, un checkpoint con R sembrado a mano) debe
  declararse explícitamente como **derivada**; nunca se presenta como estado original.
- **Benchmarks:** con el 47 cambian el número de partículas y algunas ramas de los consumidores de `Rand_set*`, así
  que las cifras anteriores y posteriores no son comparables en ventanas con efectos. Además, un benchmark desde un
  checkpoint histórico empieza con R constante hasta el siguiente `Seed_set`. Las líneas base deben rehacerse con
  checkpoints escritos por el 47, o derivados y declarados.

**Estado inicial:**
- `VU1Interpreter::reset()` (arranque y `syncCoreSubsystems`) deja R = `0x3F800000`, el estado 0.
- Es el valor que deja el kernel EE (rutina `0xE3D8`: `ctc2 $zero, vi20`) y el que tienen los savestates de PCSX2
  anteriores a `Game_init`.
- Un reinicio de la VU0 por `FBRST` no toca R. El traductor ni siquiera guarda el bit RS0, y PCSX2 (`vu0ResetRegs`)
  solo limpia `VPU_STAT`/`FBRST`.
- No hay semillas específicas de ningún juego: DMC siembra R con su propio `Seed_set` (`vrinit` de `0x3E989375`).

## Procedencia y diferencias

| Punto | PR #469 (abierta, `0f93c89a`) | PCSX2 2.8.2 | PCSX2 master `a06903e8` | Consola (issue #439, SCPH-77001) | Parche 47 |
|---|---|---|---|---|---|
| `VRNEXT` escribe `ft` | sí | sí | sí | sí | sí |
| `VRNEXT` con `ft = vf0` | avanza | intérprete: **no avanza**; JIT: avanza | avanza | **avanza** | avanza |
| `CFC2 R` | 32 bits de `ctx->vu0_r` | JIT: **23 bits** | JIT: 23 bits | **R completo** | R completo |
| `CTC2 R` | forma R (macro) | forma R | forma R | — | forma R |
| Dónde vive R | `ctx->vu0_r`, **por contexto EE** | un R (`VI[REG_R]`) | un R | un R por VU0 | `m_vu0.state().r`, uno por instancia de runtime |
| Ayudantes | `ps2_vu_r_value/next` en `ps2_runtime_macros.h` | — | — | — | en línea; sin tocar cabeceras compartidas |

Cuando PCSX2 contradice la medición de consola, se sigue la consola. Ninguno de esos dos casos aparece en DMC (solo
usa `vrnext.x vf5,R` y `vrinit R,vf5x`).

**Retirada:** cuando el vendor tenga upstream con la semántica de la PR #469 y un R único por VU0. Si upstream deja R
por contexto, el parche debe reducirse a la parte del almacenamiento.

## Pruebas

**Fuentes de verdad:** los vectores de consola (#439) y un modelo independiente, el LFSR como `std::bitset<23>`. La
cabecera `vu0_r_emitted_code.h` contiene el código emitido.

**`code_generator_tests.cpp`:** «VU0 R register instructions use the runtime's VU0 R» sustituye a «VU random helpers
emit line comments on separate lines», que comprobaba los comentarios del generador inventado. La nueva prueba compara
token a token la salida del generador con la cabecera en estos casos:
- `vrnext.x vf5`, `vrnext vf0`, máscara vacía, `.xz`;
- `vrget.yw`;
- `vrinit` y `y`/`x`, `vrxor .w`;
- `CFC2`/`CTC2 R`;
- `CTC2 FBRST`, que no toca R.

**`ps2_runtime_expansion_tests.cpp`:**
- 12 pruebas nuevas que ejecutan exactamente ese código emitido:
  - consola;
  - `vf0` y máscara vacía; `.xz`/`.yw`;
  - `VRINIT`/`VRXOR`; mantisa cero;
  - `CTC2`/`CFC2`;
  - 4 096 pasos y periodo 2^23 − 1;
  - varios contextos EE; dos instancias;
  - estado inicial y microprograma sin R;
  - macro↔micro; CORE.
- La prueba existente «VU0 microprogram preserves the architectural RNG state» pasa a leer R del estado de la VU0 y
  comprueba que `ctx->vu0_r` ya no es ni fuente ni copia.

| Suite (aislada, Ninja, mismo entorno) | Resultado | Fallas por nombre |
|---|---|---|
| Cadena de `master`, 42 + 44 + 45 + 46 | 588/598 | 10 preexistentes |
| Cadena de `master`, 42 + 44 + 45 + 46 + 47 | 600/610 | las mismas 10 |
| Con el parche 43 añadido, sin el 47 | 597/607 | las mismas 10 |
| Con el parche 43 añadido, con el 47 | 609/619 | las mismas 10 |
| Ídem, sin el 47 y solo con sus pruebas | 605/619 | las 10 + 4 discriminantes (generador, macro↔micro, estado inicial/microprograma, prueba existente de RNG) |

Con el generador Visual Studio 17 2022, el de `scripts/pipeline.py`, la cadena de `master` con el 47 da
602/610: las 8 fallas preexistentes de `master` con ese generador, por nombre, y ninguna nueva.

## Regeneración

**Este parche cambia el recompilador:** sin regenerar, el código EE existente sigue usando `ctx->vu0_r` y el defecto
permanece aunque el runtime sea el nuevo. `scripts/pipeline.py` no comprueba con qué vendor se compiló `ps2_recomp`, así
que hay que ejecutar `tools` antes de `generate`:

```
git -C vendor/PS2Recomp checkout --detach 14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7   # solo si el vendor ya existe
python scripts/pipeline.py bootstrap
python scripts/pipeline.py tools
python scripts/pipeline.py prepare --elf <ELF>
python scripts/pipeline.py generate
python scripts/pipeline.py build
```

- Con el mismo TOML (`recomp/symtabfirst.toml`) y el mismo ELF, entre 10 129 ficheros generados cambian **exactamente**
  los 5 de la tabla: `Seed_set` y las cuatro `Rand_set*`.
- `build` copia al árbol activo solo los ficheros cuyo contenido cambia; ninguna cabecera compartida con el código
  generado se modifica.
- Las 7 líneas `PROT3W` del parche 34 (`Morph_calc_h` 2, `Morph_sub_h` 5) siguen idénticas:
  `_MM_SHUFFLE(3,0,2,1)`.

## Validación en el juego

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

- Frente al diagnóstico con el que se comparó PCSX2: fotogramas idénticos en la oficina (6 606/6 606) y en el castillo
  (4 956/4 956), y las 241 423 llamadas a `Seed_set`/`Rand_set*` desde el menú principal, iguales.
- GS por CPU: oficina, 300 s, estable y sin errores.
- IA, daño y combate: no validados en partida.
