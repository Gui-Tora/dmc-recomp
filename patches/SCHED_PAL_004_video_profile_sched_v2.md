# SCHED_PAL_004_video_profile_sched_v2.patch — parche 42 (experimental, opt-in)

**Estado:** entrada 42 de `upstream.lock.json`. Nota: `analysis/notes/SCHED_PAL_VIDEO_PROFILE.md`.

| Campo | Valor |
|---|---|
| Commit base | `205151143b01769d58f3327f4dbbf73c6d182581` (41 parches) |
| `patched_commit` con 42 parches | `f03ffbde1ac5719c01baca2952b9fb2232a21db8` (árbol `f06cc1f057b6fbe412b6eb0f1996da5a62294777`) |
| SHA-256 | `91fa3a7a46205b09808b2d531c2fe8f2305d2de2707c0eb590ebec2b5d87288f` |
| Archivos | 12 (+1094/−10) |
| Exe validado | `3feb207453cc5dd7067dc72576ecdd09633035b0b99aa69c64956f6fe7d793d3` (build incremental desde `20515114`) |
| Exe de referencia de 41 parches | `60cfc841853f645e7154a83c1406122d468be197292c4ab25a1fe23278887451` |

## Problema

- **Cadencia:** el planificador del EE emite VBlanks cada 16 667 µs (4 915 299 ciclos EE), también cuando el juego
  declara un modo PAL. Devil May Cry (SLES_503.58) declara PAL entrelazado (`sceGsResetGraph`, CRT `0x3`).
- **Efecto medido:** sus películas PSS avanzan con el tiempo del guest. A 60 fields/s producen audio más deprisa de
  lo que lo consume el dispositivo, y el audio PSS se recorta de forma continua: 16,7–17,7 % en la demo `0x234`.
  Con 50 Hz el recorte continuo desaparece.
- **Persistencia:** el modo declarado no se guardaba en los checkpoints. Un checkpoint tomado después de la
  declaración volvía a 60 Hz al cargarlo.

## Cambio

Todo es opcional. Sin variables, el runtime se comporta como con 41 parches.

1. **Perfil de vídeo** (`ps2xRuntime/src/lib/Kernel/sched_vblank_profile.h`, nuevo y privado del runtime;
   `EeScheduler.cpp`):
   - el guest declara el modo con `SetGsCrt` / `sceGsResetGraph` (`Syscalls/System.cpp`, `Stubs/GS.cpp`). Modo,
     código CRT y entrelazado se guardan en un único atómico;
   - `currentVBlankPeriod()`:
     - forzado (`PS2X_SCHED_VBLANK_HZ`) si existe;
     - si no, PAL (20 000 µs = **5 898 240 ciclos**) cuando `PS2X_SCHED_VIDEO_PROFILE=auto` y el modo declarado es
       PAL;
     - en cualquier otro caso, el periodo histórico;
   - el periodo se lee **solo** al programar el siguiente VBlankStart y en el arranque en frío (`reset()`). El
     VBlankStart y el VBlankEnd ya pendientes conservan sus plazos: no se pierde, duplica ni reordena ningún VBlank;
   - un cambio de periodo se registra una vez: `[SCHED:profile] tick … next VBlankStart in … EE cycles`.
2. **Unión con el parche 41** (`processDueDeadlines`), con una sola programación del siguiente VBlankStart:

   ```cpp
   const auto hostBase = ps2x::sched::boundHostDebt(scheduled.hostDeadline, std::chrono::steady_clock::now());
   scheduleEvent(scheduled.deadlineCycle + nextPeriodCycles, hostBase + nextHostPeriod, VBlankStart);
   ```

   El plazo en ciclos lo fija el perfil y la base de pared el parche 41. Son independientes: sin
   `PS2X_SCHED_MAX_HOST_LAG_MS`, `hostBase` es el plazo anterior; sin perfil ni forzado, el periodo es el histórico.
3. **Checkpoint SCHED v2** (`checkpoint_format.h`, `checkpoint.h`, `checkpoint_io.cpp`, `checkpoint_sections.cpp`).
   Ver el contrato más abajo.
4. **`ps2xTest`:** `sched_vblank_tests.cpp` (5 tests) y `sched_checkpoint_tests.cpp` (12 tests), más su alta en
   `CMakeLists.txt` y `main.cpp`.

## Activación

| Variable | Efecto |
|---|---|
| ninguna | periodo histórico (16 667 µs): igual que con 41 parches |
| `PS2X_SCHED_VIDEO_PROFILE=auto` | 50 Hz cuando el guest declara PAL; NTSC y modo desconocido siguen en el periodo histórico. `off` o vacío lo desactiva; otro valor se ignora con aviso |
| `PS2X_SCHED_VBLANK_HZ=N` (24–120) | periodo forzado de `1/N` s, **con prioridad sobre `auto`**. Útil con checkpoints antiguos cuyo modo es desconocido (`=50`) |
| `PS2X_SCHED_MAX_HOST_LAG_MS=50` | parche 41, **independiente**: el perfil PAL no lo activa |

**Configuración usada para probar el audio PSS de DMC:**

```
PS2X_SCHED_VIDEO_PROFILE=auto
PS2X_SCHED_MAX_HOST_LAG_MS=50
PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000
PS2X_SD_ADMA=1
```

- **Checkpoints antiguos:** con ellos el PAL automático **no** se activa, porque su modo se restaura como desconocido.
  Para obtener 50 Hz desde ellos hay que forzarlo con `PS2X_SCHED_VBLANK_HZ=50`.

## Contrato de checkpoint

- **Formato global:** el formato `.dmck` sigue en **versión 2** (`kFormatVersion` no cambia).
- **SCHED pasa de v1 a v2:**

  ```
  SCHED v2 = cuerpo SCHED v1 (sin cambios)
           + u8 mode       0 = desconocido, 1 = NTSC, 2 = PAL
           + u8 crtMode    código declarado; 0xFF = nada declarado
           + u8 interlace  0 o 1; 0xFF = nada declarado
           + u8 reserved   0
  ```

  El bloque se valida antes de tocar el estado del planificador. Se exige consumo exacto: los bytes sobrantes o una
  sección truncada se rechazan.
- **Identidades aceptadas:**

  | Identidad en la cabecera | Contrato exigido | Resultado |
  |---|---|---|
  | `5243f27f2dc5a8a93bf496298dfb9193904e0b7c9bc832a5bd830613e75d4fdc` (nueva) | SCHED v2 | aceptado; el modo guardado se restaura |
  | `c3db86c055f4c19f3bf496298dfb9193904e0b7c9bc832a5bd830613e75d4fdc` (antigua) | exactamente el contrato SCHED v1 validado | aceptado con `[CKPT:LOAD] legacy checkpoint identity (SCHED v1)`; modo **desconocido** |
  | cualquier otra | — | rechazado (`checkpoint runtime ABI mismatch`) |

- **Garantías del contrato antiguo:** se deriva del actual cambiando solo SCHED (2 → 1). Su identidad está fijada con
  `static_assert` a la medida en los 8 checkpoints existentes.
- **Rechazos:** se rechazan las identidades arbitrarias, los cruces (identidad nueva con SCHED v1, identidad antigua
  con SCHED v2), las versiones de sección desconocidas, las secciones duplicadas, los CRC de cabecera o sección
  incorrectos y los bloques de modo inválidos.
- **Al cargar:**
  - con SCHED v2 y `PS2X_SCHED_VIDEO_PROFILE=auto`, un modo PAL se restaura y activa 50 Hz automáticamente;
  - con SCHED v1, el modo se restaura como desconocido;
  - el primer VBlank después de cargar respeta el ciclo guardado. El periodo nuevo se aplica desde el siguiente.
- **Al guardar:** siempre SCHED v2.
- **Compatibilidad hacia atrás:** los ejecutables anteriores a este parche **no** pueden leer checkpoints SCHED v2.
  Comprobado con el exe de 41 parches (`60cfc841`) sobre una copia de un checkpoint v2:
  `[CKPT:LOAD] FATAL: checkpoint runtime ABI mismatch`.

## Tests

`ps2x_tests`: **572** tests (555 con 41 parches + 5 `SchedVBlankProfile` + 12 `SchedCheckpointV2`). **564 pasan**,
con las mismas 8 fallas que con 41 parches. El resultado es el mismo en seis configuraciones: ninguna, `auto`, L50,
`auto` + L50, F50 + L50 y F50.

Selftest del runtime (`DMC_CHECKPOINT_SELFTEST=1`): **97 PASS / 0 FAIL**, identidad `5243f27f…`.

## Validación en el juego (exe `3feb2074`)

- **Checkpoints:**
  - los 8 checkpoints SCHED v1 cargan, con el modo desconocido;
  - un checkpoint SCHED v2 de la fase anterior (sin DEBT) carga y restaura PAL;
  - un checkpoint SCHED v2 nuevo guarda el bloque `[2, 3, 1, 0]`, y sus 12 secciones son idénticas byte a byte a
    las del anterior.
- **Prueba decisiva** desde el checkpoint v2, con el mismo guion de menú y dos repeticiones:

  | Configuración | Recortes |
  |---|---|
  | `auto` + L50 | 0 % y 0,82 % (este último por inferencia, por una parada del dispositivo de audio del host) |
  | F50 + L50 | 0 % y 0 % |
  | `auto` sin L50 | 0,91–0,93 %, todo en la ráfaga de recuperación tras cargar la segunda película |
  | 60 Hz histórico | 17,5–17,7 % |

- **Demo `0x234`** (recorrido de atracción desde el checkpoint v2, `auto` + L50):
  - PCM idéntico byte a byte a la referencia extraída de la ISO;
  - 0 recortes y 0 subdesbordamientos, con el anillo en 40 ms y 49,85 fields/s de pared;
  - el recorrido completo de 9 películas no tuvo recortes en esa corrida.
- **Regresiones:**
  - los WAV XAG y PSS son iguales a sus referencias, incluidos el fundido, la oficina, el checkpoint XAG v4, el
    castillo con guion de gameplay y el GS asíncrono;
  - la suite del GS no tiene fallos nuevos;
  - 10 130 archivos EE generados intactos.

La ausencia de recortes **no** es una garantía universal: en otra repetición hubo recortes que, por inferencia, se
deben a una parada del dispositivo de audio del host.

## Limitaciones

1. **Experimental.**
2. L50 solo se ha validado en una máquina.
3. Los checkpoints SCHED v2 no son compatibles hacia atrás con ejecutables anteriores.
4. Los checkpoints SCHED v1 no tienen información PAL.
5. **No se ha verificado** la respuesta visible de Dante al mando.
6. La duración del VBlank sigue siendo de 500 µs.
7. El PAL no entrelazado no está modelado con la precisión de PCSX2.
8. `CSR.FIELD` no se ha ajustado.
9. `SetTargetFPS(60)` sigue produciendo una cadencia de presentación 6:5 cuando el guest va a 50 Hz.
10. Se desconoce la latencia audiovisual absoluta.
11. Las paradas del dispositivo de audio del host son un problema independiente que este parche no corrige.

No implica sincronización audiovisual perfecta, emulación completa de PS2 ni gameplay en tiempo real.
