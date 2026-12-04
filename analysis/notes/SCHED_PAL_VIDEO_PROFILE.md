# SCHED_PAL — Perfil de vídeo PAL y checkpoints SCHED v2 (parche 42, experimental)

- **Fechas:**
  - diagnóstico SCHED_PAL_001: 2026-11-26;
  - diseño SCHED_PAL_002 y checkpoints SCHED_PAL_003: 2026-11-27;
  - rebase sobre el parche 41 y validación SCHED_PAL_004: 2026-12-04.
- **ELF:** `SLES_503.58` PAL, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`.
- **Base:** `master` `aac3f89f` (PR #20), vendor `205151143b01` (41 parches), exe de referencia `60cfc841…`.
- **Resultado:** `patches/SCHED_PAL_004_video_profile_sched_v2.patch`, SHA-256
  `91fa3a7a46205b09808b2d531c2fe8f2305d2de2707c0eb590ebec2b5d87288f`. `patched_commit` con 42 parches:
  `f03ffbde1ac5719c01baca2952b9fb2232a21db8` (árbol `f06cc1f0…`). Exe validado `3feb2074…`.
- **Alcance:** experimental y opt-in (`PS2X_SCHED_VIDEO_PROFILE=auto`, `PS2X_SCHED_VBLANK_HZ`). Cambia el contrato de
  la sección SCHED del checkpoint (v1 → v2), no el formato global. No regenera el EE.
- **Manifiesto:** `patches/SCHED_PAL_004_video_profile_sched_v2.md`. **Relacionado:** [SCHED_DEBT_HOST_LAG.md](SCHED_DEBT_HOST_LAG.md)
  (parche 41).
- **Evidencia local** (no versionada):
  - `analysis/local/SCHED_PAL_001_DIAGNOSIS.md`, `SCHED_PAL_001_EXPERIMENT.md`, `SCHED_PAL_002_DESIGN.md`,
    `SCHED_PAL_002_VALIDATION.md`, `SCHED_PAL_003_CHECKPOINT_DESIGN.md`, `SCHED_PAL_003_VALIDATION.md`,
    `POST_MERGE_009.md`, `SCHED_PAL_004_REBASE.md`, `SCHED_PAL_004_VALIDATION.md`;
  - `analysis/local/sched_pal_001/` … `sched_pal_004/`: parches intermedios, exes, corridas, WAV, métricas y
    herramientas.

Clasificación: **HECHO**, **INFERENCIA**, **HIPÓTESIS**, **UNKNOWN**.

## 1. Problema

- **Síntoma:** con el parche 40 (audio PSS por ADMA) las películas suenan, pero con saltos continuos.
- **Causa (HECHO, SCHED_PAL_001):**
  - el planificador del EE emite un VBlank cada 16 667 µs (4 915 299 ciclos) en todos los modos;
  - DMC declara PAL entrelazado: `sceGsResetGraph(omode 3, interlace 1)` en el tick 10 del arranque en frío;
  - a 60 fields/s el guest produce 1,2 veces el audio que consume el dispositivo, y el anillo recorta. En la demo
    `0x234` se recorta un 16,7–17,7 %.
- **Contrato de referencia (HECHO, lectura de código de PCSX2 `fd9d310c`):**
  - PAL entrelazado: 50,00 Hz, `HalfFrame` = 5 898 240 ciclos = 20 000 µs;
  - antes de `SetGsCrt`: 60 Hz;
  - un cambio de modo conserva el ciclo absoluto del evento pendiente, y el nuevo periodo rige desde el siguiente.

## 2. Hipótesis refutadas y correcciones

| Hipótesis o afirmación | Apoyo | Evidencia que la refutó o corrigió | Estado |
|---|---|---|---|
| «Pasar a 50 Hz basta» (SCHED_PAL_001) | a 50 Hz la demo estable no recorta | con 50 Hz siguen las ráfagas por la deuda de pared | refutada; se separó en dos parches (41 DEBT y este) |
| Persistir el modo en `SMODE1.CMOD` sin cambiar el formato (SCHED_PAL_002, alternativa) | no requiere tocar el contrato de checkpoint | decisión del usuario en SCHED_PAL_003: SCHED v2 con lectura de v1 | descartada |
| «`run()` hace `reset()` antes de `loadFull`» (primera versión del diseño de SCHED_PAL_003) | — | lectura de `ps2_runtime.cpp`: `reset()` solo en el arranque en frío | corregida; la conclusión (nada borra el modo restaurado) no cambia |
| Los recortes residuales de PAL3 (0,75–1,27 %) son la ráfaga de recuperación tras la carga (HIPÓTESIS de SCHED_PAL_003) | aparecen igual con `auto` y con F50 | SCHED_PAL_004: con L50, 0 de 4 corridas tienen la ráfaga; sin DEBT, 7 de 7 | confirmada en su parte medible; otra causa independiente: paradas del dispositivo de audio del host |
| El guion START/CROSS de PAL3 lleva a la demo `0x234` | — | entra en NEW GAME; la demo se alcanza con START, CROSS (idioma) y reposo | corregida en SCHED_PAL_004 |
| `PAL3_wip1` | — | salto de línea literal en un `fprintf` (C2001) | corregido antes de compilar; no fue candidato |
| Tasas de pared del monitor por muestra | — | el monitor publica el vsync en pasos de 60 ticks: alias. Se usa el consumo del dispositivo por ventana de 50 fields | corregida la herramienta de medida |
| Sección SCHED con id 5 en la herramienta de inspección | — | el id es 4 | corregida la herramienta |

## 3. Cambio

- **Perfil:**
  - el guest declara el modo (HLE `sceGsResetGraph`, syscall `SetGsCrt`);
  - `0x0/0x2` → NTSC y `0x1/0x3` → PAL; cualquier otro modo (VESA, DTV, DVD) queda desconocido;
  - modo, CRT y entrelazado se guardan en un atómico empaquetado.
- **Política:**
  1. forzado (`PS2X_SCHED_VBLANK_HZ`, 24–120);
  2. si no, PAL a 20 000 µs con `PS2X_SCHED_VIDEO_PROFILE=auto`;
  3. si no, el periodo histórico.
- **Programación:**
  - el periodo se lee solo al programar el siguiente VBlankStart (y en el arranque en frío);
  - el VBlankStart y el VBlankEnd pendientes conservan sus plazos;
  - con el parche 41, una única llamada
    `scheduleEvent(deadlineCycle + periodo, boundHostDebt(anterior, ahora) + periodo de pared, VBlankStart)`.
- **Independencia de DEBT:** sin `PS2X_SCHED_MAX_HOST_LAG_MS`, la base de pared es el plazo anterior; sin perfil, el
  periodo es el del parche 41.
- **Checkpoint SCHED v2:**
  - cuerpo v1 + `u8 mode, u8 crtMode, u8 interlace, u8 reserved`;
  - formato global en versión 2;
  - identidad nueva `5243f27f2dc5a8a93bf496298dfb9193904e0b7c9bc832a5bd830613e75d4fdc`;
  - la antigua `c3db86c0…` solo se acepta con el contrato SCHED v1 exacto (`static_assert`), y el modo se restaura
    como desconocido.

## 4. Rebase sobre el parche 41 (SCHED_PAL_004, HECHO)

- **Conflictos:** `git apply --3way` del candidato PAL3 (`4d1c6831…`) sobre `20515114` dio conflicto en 3 archivos:
  `EeScheduler.cpp`, `ps2xTest/CMakeLists.txt` y `ps2xTest/src/main.cpp`.
- **Resolución:**
  - se conservan los dos lados;
  - en `processDueDeadlines`, la única línea nueva es `hostBase + nextHostPeriod`;
  - 9 de 12 archivos son idénticos byte a byte a los de PAL3, incluido `checkpoint_format.h`.
- **Build:** 24 objetos del runtime, 0 de `generated`. Los 10 130 archivos EE no cambian.
- **Reproducción:**
  - el lock de 42 parches da `f03ffbde…` (árbol `f06cc1f0…`);
  - desde un clon limpio de GitHub y desde un clon local, durante la promoción;
  - antes, dos veces durante la fase.

## 5. Validación (exe `3feb2074`)

- **Tests:**
  - 572 registrados (555 + 5 `SchedVBlankProfile` + 12 `SchedCheckpointV2`);
  - 564 pasan, con los mismos 8 fallos preexistentes;
  - el resultado se repite en seis configuraciones (ninguna, `auto`, L50, `auto` + L50, F50 + L50, F50);
  - selftest de checkpoint: 97 PASS / 0 FAIL.
- **Checkpoints:**
  - los 8 SCHED v1 cargan, con el modo desconocido. Con `auto` siguen a 60 Hz; con F50, el primer VBlank sale en el
    ciclo guardado;
  - el checkpoint SCHED v2 de PAL3 carga en PAL4: `tick 3001 at cycle 17689805889: next VBlankStart in 5898240`;
  - el checkpoint v2 nuevo de PAL4 guarda el modo PAL persistente (bloque `[2, 3, 1, 0]`), y sus 12 secciones son
    idénticas a las del de PAL3;
  - **prueba negativa** (promoción): el exe de 41 parches sobre una copia de un checkpoint v2 da
    `[CKPT:LOAD] FATAL: checkpoint runtime ABI mismatch`. El original no cambia.
- **Prueba decisiva** desde el checkpoint v2 (mismo guion de menú, dos repeticiones):

  | Configuración | Recortes |
  |---|---|
  | `auto` + L50 | 0 % y 0,82 % (este último, por inferencia, por una parada del dispositivo de audio del host) |
  | F50 + L50 | 0 % y 0 % |
  | `auto` sin L50 | 0,91–0,93 %, en la ráfaga tras cargar la película |
  | 60 Hz histórico | 17,5–17,7 % |

- **Demo `0x234`** desde el checkpoint v2, con `auto` + L50:
  - PCM idéntico byte a byte a la referencia de la ISO;
  - 0 recortes y 0 subdesbordamientos en la corrida validada;
  - el recorrido completo de atracción (9 películas) no tuvo recortes en esa corrida.
- **Contenido del guest:** con las mismas pulsaciones, `auto` e histórico dan WAV idénticos byte a byte. El cambio
  de cadencia no altera el contenido.
- **Regresiones:**
  - los WAV XAG y PSS son iguales a sus referencias (oficina, fundido, v4, castillo con gameplay, GS asíncrono);
  - en las corridas con pad, el contenido es el mismo desplazado 2 fields, una varianza preexistente del reloj de
    pared que también aparece a 60 Hz.

## 6. Limitaciones

1. **Experimental.**
2. L50 solo se ha validado en una máquina.
3. Los ejecutables anteriores al parche 42 no leen los checkpoints SCHED v2.
4. Los checkpoints SCHED v1 no tienen información PAL. Con ellos, `auto` no activa 50 Hz: hay que forzarlo con
   `PS2X_SCHED_VBLANK_HZ=50`.
5. **No se ha verificado** la respuesta visible de Dante al mando: la build no vuelca imágenes y el WAV no lo
   demuestra.
6. El VBlank sigue durando 500 µs (PCSX2: unos 1 568 µs en PAL; el valor real en hardware es UNKNOWN).
7. El PAL no entrelazado se trata como 50 Hz, no como los 49,76 Hz de PCSX2.
8. `CSR.FIELD` no se ha ajustado.
9. `SetTargetFPS(60)` sigue produciendo una cadencia de presentación 6:5 cuando el guest va a 50 Hz.
10. Se desconoce la latencia audiovisual absoluta.
11. Las paradas del dispositivo de audio del host pueden recortar; ni PAL ni DEBT las corrigen.

La ausencia de recortes en las corridas validadas no es una garantía universal. Este parche no implica sincronización
audiovisual perfecta, emulación completa de PS2 ni gameplay en tiempo real.
