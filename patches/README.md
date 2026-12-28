# Cambios generales de runtime

Guardar aquí parches revisables contra el commit de upstream.lock.json si
un bloqueo demuestra un fallo general. Cada parche debe documentar causa,
reproducción, validación y commit base.

## Convención de archivos

- `NOMBRE.patch`: diff puro, aplicable directamente con `git apply`
  (sin comentarios ni encabezados humanos — un comentario `#` antes del
  primer `diff --git` rompe `git apply`).
- Cada patch debe tener documentación asociada (causa, reproducción,
  fix, validación), en una de estas dos formas:
  - **A) companion `NOMBRE.md`** junto al patch, en este mismo
    directorio (patrón original, usado por `BLOCKER_002_cdmodule_service`); o
  - **B) una nota técnica ya existente bajo `analysis/notes/`**,
    referenciada explícitamente desde la tabla de "Patches activos" más
    abajo — usado cuando el patch agrupa trabajo ya cubierto en detalle
    por informes de investigación existentes, para no duplicar
    documentación extensa.

No crear un nuevo `.md` de patch que solo repita/resuma un informe de
`analysis/notes/` ya existente — enlazar directamente ese informe.

## Mecanismo de aplicación (`scripts/pipeline.py bootstrap`)

`upstream.lock.json` declara `patches[]` (lista ordenada de
`{path, sha256}`, rutas relativas a la raíz del proyecto),
`patch_identity` (autor/fecha/mensaje fijos) y `patched_commit` (el
commit sintético esperado). `bootstrap()`, solo cuando clona
`vendor/PS2Recomp` desde cero:

1. fija `core.autocrlf=false` en el clon antes de cualquier checkout
   (necesario para que el resultado sea idéntico bit a bit
   independientemente de la configuración global de git del host);
2. hace checkout del commit baseline real (`commit`, recuperable del
   remoto);
3. verifica SHA256 de **todos** los patches antes de tocar el árbol;
4. aplica cada patch en orden (`git apply --check` + `git apply`; ante
   cualquier fallo, revierte al baseline limpio con `git reset --hard`
   y aborta explícitamente — nunca deja baseline + un subconjunto de
   patches aplicado);
5. genera un commit determinista vía `git commit-tree` (autor,
   committer, fecha y mensaje fijos en `patch_identity`; sin rama, sin
   hooks, sin depender de `user.name`/`commit.gpgsign` del host) y
   verifica que su hash coincide exactamente con `patched_commit`;
6. deja `HEAD` detached en `patched_commit` (mismo modelo que el
   checkout de la baseline pura: sin rama local).

`upstream()` (invocado antes de `build`/`run`) verifica en O(1) que
`HEAD == patched_commit` (o `== commit` si `patches[]` está vacío) y que
el working tree está limpio — sigue detectando cualquier drift
accidental exactamente igual que antes, solo que el commit "reconocido"
ahora es baseline+patchset en vez de baseline puro. `commit` (el
baseline real) nunca se sustituye por un commit sintético: ambas
identidades quedan separadas en el lock.

Detalle completo del algoritmo, verificación de determinismo (CRLF,
reproducibilidad, dos clones independientes desde GitHub) y migración:
`analysis/notes/BLOCKER_002_indirect_jump_top_of_ram.md`, FASE K.

## Patches activos

Orden de aplicación = orden declarado en `upstream.lock.json: patches[]`
(cada uno se aplica sobre el resultado del anterior; ver mecanismo
arriba). Los cincuenta y dos patches actualmente activos en esta rama experimental (identificadores 1–52; en `master`
falta el 43, que solo necesita el backend GPU):

1. `BLOCKER_002_cdmodule_service.patch` (convención A — companion
   local): servicio HLE mínimo de lectura de CD para Devil May Cry
   (`SLES_503.58`). Documentación: `BLOCKER_002_cdmodule_service.md`
   (este directorio), causa/validación completas también en
   `analysis/notes/BLOCKER_002_indirect_jump_top_of_ram.md`.

2. `BLOCKER_003_cdmodule_movie_streaming.patch` (convención B): HLE de
   las RPCs de CDMODULE.IRX para arranque/transferencia por
   bloques/cierre/estado de reproducción de películas (PSS),
   `fno=9/0xA/0xC/0xD`. Documentación:
   `analysis/notes/BLOCKER_003_cdmodule_movie_streaming.md`.

3. `BUILD_ffmpeg_private_link_scope.patch` (convención B, patch de
   build sin blocker asociado): cambia el link scope de FFmpeg en
   `ps2xRuntime` de `PUBLIC` a `PRIVATE` en `CMakeLists.txt`, requerido
   para que el build reproducible con FFmpeg activo (`PS2X_HAS_FFMPEG`)
   no propague símbolos/includes de FFmpeg a consumidores que no los
   necesitan. Diff de 13 líneas, autoexplicativo; sin nota dedicada.

4. `BLOCKER_004_runtime_p37_p312.patch` (convención B): agrupa el
   trabajo de runtime acumulado y validado de P3.7 a P3.12 para
   BLOCKER_004 — separación y endurecimiento del `RuntimeGuestArena`/
   heap guest, asignación de pila de callbacks asíncronos, soporte
   MPEG/audio ya requerido por el pipeline, y el fix de orden de lotes
   de invocaciones pendientes del scheduler (P3.12). Incluye
   instrumentación de diagnóstico marcada explícitamente como temporal
   (`temporary`, `Remove once BLOCKER_004 is closed`) — deliberadamente
   sin retirar todavía: este patch representa el runtime exacto usado
   para las validaciones P3.11/P3.12; su limpieza será una fase
   separada. Documentación (no duplicada aquí, ver cada informe):
   - `analysis/notes/BLOCKER_004_pss_video_output.md` — historia
     canónica y acumulativa de BLOCKER_004.
   - `analysis/notes/BLOCKER_004_P36_HEAP_COLLISION_AUDIT.md` — auditoría
     de colisión de heap en runtime (P3.6).
   - `analysis/notes/BLOCKER_004_ASTRA_P311_OVERNIGHT.md` — contrato de
     `sceMpegInit`, loop de reproducción autónomo (P3.11).
   - `analysis/notes/BLOCKER_004_FABLE_P3111_CAUSAL_AUDIT.md` —
     auditoría causal adversarial que localizó la inversión de orden de
     lotes del scheduler (P3.11.1).
   - `analysis/notes/BLOCKER_004_P312_SCHEDULER_BATCH_ORDER.md` — diseño,
     implementación y validación byte-exacta del fix de orden de
     invocaciones pendientes (P3.12).

5. `BLOCKER_004_p313_scempeginit_experiment.patch` (convención B).
   **EXPERIMENTAL / NOT A PRODUCTION FIX.** Añade una matriz de 4 modos
   opt-in (`DMC_P313_INIT_MODE=baseline|ownership|queued|full`) sobre
   `sceMpegInit`, usada exclusivamente para determinar experimentalmente
   qué continuidad de estado host hace falta para cruzar el primer
   `sceMpegGetPicture` — no implementa ningún diseño de producción.
   `baseline` (el valor por defecto cuando la variable está ausente) es
   byte-a-byte idéntico al comportamiento validado en
   `BLOCKER_004_runtime_p37_p312.patch`. Se preserva reproduciblemente
   porque P3.14 construirá sobre este estado exacto ya validado
   dinámicamente (8 corridas `full`, 3/3 y 5/5 reproducibles).
   Documentación (no duplicada aquí):
   - `analysis/notes/BLOCKER_004_P313_SCEMPEGINIT_OWNERSHIP_MATRIX.md` —
     tabla de ownership completa, diseño de los 4 modos, resultados de
     las 8 corridas (P3.13).
   - `analysis/notes/BLOCKER_004_P3131_VISUAL_LANGUAGE_TRACE.md` —
     seguimiento visual observacional, primera salida de UI reconocible
     confirmada, resolución de la variación de idioma como secuencia
     PAL fija de 2 páginas (P3.13.1).

6. `BLOCKER_004_p314_sync_vibuf_redecode.patch` (convención B). Sobre
   el `sceMpegInit` de `ownership` (P3.13), reemplaza el diseño de
   "decoder preservado" por un decoder FFmpeg **fresco** post-init,
   alimentado sincrónicamente desde el `viBuf` guest superviviente,
   con consumo guest-visible espejado hacia `blockCursor`/
   `pendingBytes` (Modelo B — efecto final observable, no la mecánica
   real de dos fases, que depende de un registro DMA/IPU de hardware
   no emulado por esta HLE) y ownership único de decode post-init
   (corta el camino asíncrono mientras el síncrono está activo).
   Corrige el deadlock determinista de inanición del productor a ~520
   KiB que la auditoría P3.14.1 encontró en la primera versión de este
   diseño. Validado 3/3 con el mismo ejecutable: techo antiguo roto
   ~25× (≥250 éxitos sostenidos de `GetPicture`/corrida), ring cruza
   `capacity` dos veces de forma reproducible, y aparece por primera
   vez en toda la investigación de BLOCKER_004 imagen de
   película/PSS reconocible (animación de fuego). Checkpoint de tipo
   `FIX_CHECKPOINT_WITH_KNOWN_CAVEATS`, no cierre de BLOCKER_004 (ver
   caveats documentados en el informe P3.14.2). Documentación (no
   duplicada aquí):
   - `analysis/notes/BLOCKER_004_P314_SYNCHRONOUS_GUEST_ES_REDECODE.md` —
     diseño e implementación inicial, validación 4/4 dentro de la
     ventana pre-inanición (P3.14).
   - `analysis/notes/BLOCKER_004_P3141_FABLE_SYNC_MPEG_AUDIT.md` —
     auditoría adversarial independiente que encontró el deadlock
     determinista y el riesgo de doble ownership de decode (P3.14.1).
   - `analysis/notes/BLOCKER_004_P3142_VIBUF_CONSUMPTION_AND_OWNERSHIP.md` —
     diseño e implementación del Modelo B, ownership único de decode,
     validación 3/3 con imagen de película reconocible (P3.14.2).

7. `BLOCKER_004_p41_scegssetdefdbuffdc_dispfb0_zero.patch` (convención
   B). Cambio de una sola línea en `sceGsSetDefDBuffDc` (HLE del SDK,
   `GS.cpp`): `disp[0].dispfb` (`FBP`) pasa de usar `zbufAddr` (valor de
   dirección de Z-buffer, `0xE0`) a literal `0`, igual que `disp[1]`.
   Root cause aislado y cerrado en P4.0.1/P4.0.2 (divergencia de
   entorno de presentación de película guest vs. hardware original,
   remontada hasta esta asignación incorrecta de campo dentro del HLE);
   validado 3/3 en P4.1: entorno guest post-fix coincide exactamente
   con las mediciones en vivo de PCSX2 original (`DISPFB2` alterna
   `0x1000`/`0x10A0`), sin regresión en progresión MPEG (150 éxitos de
   `GetPicture` en las 3 corridas), y mejora visual reproducible y
   dramática (fotogramas completos y coherentes en vez de bandas/
   fragmentos). Checkpoint `FIX_CHECKPOINT_WITH_KNOWN_CAVEATS` —
   `AMOD` (bit6 de `PMODE`) permanece divergente (no tocado
   deliberadamente en este patch, ver informe) y la semántica PSM/
   formato de píxel de P3.15.2 sigue sin auditar; no es un cierre
   global de BLOCKER_004. Documentación (no duplicada aquí):
   - `analysis/notes/BLOCKER_004_P40_FABLE_GS_PRESENTATION_CAUSAL_BASELINE.md` —
     baseline causal independiente que primero ubicó la divergencia en
     el entorno de presentación GS (P4.0), con una teoría de EN1/
     circuito-1 posteriormente retractada.
   - `analysis/notes/BLOCKER_004_P401_MOVIE_DISPLAY_ENV_RECONCILIATION.md` —
     reconciliación con mediciones directas de PCSX2 original,
     retracción explícita de la teoría EN1, aislamiento del nodo de
     divergencia en la construcción del entorno guest antes de la
     escritura GS (P4.0.1).
   - `analysis/notes/BLOCKER_004_P402_SCEGSSETDEFDBUFFDC_ROOT_CAUSE.md` —
     cierre de causa raíz: cómputo exacto de `zbufAddr`, identificación
     del escritor real de `disp[1].dispfb=0xA0` en código guest, y
     prueba por simetría de que `disp[0].dispfb` debe inicializarse en
     `0` (P4.0.2).
   - `analysis/notes/BLOCKER_004_P41_SCEGSSETDEFDBUFFDC_DISPFB0_ZERO_FIX.md` —
     implementación del fix de una línea y validación causal A/B 3/3
     (P4.1).

8. `BLOCKER_004_p413_scegssetdefdbuffdc_drawenv_frame_zero.patch`
   (convención B). Cambio de una sola línea en `sceGsSetDefDBuffDc`
   (HLE del SDK, `GS.cpp`): el `FRAME FBP` de los draw-envs del segundo
   slot (`draw11`/`draw12`) pasa de usar `zbufAddr` (`0xE0`) a literal
   `0`, igual que `draw01`/`draw02` — la MISMA clase de bug que el
   patch 7 corrigió para el entorno de *display* (`dispfb0`), esta vez
   en el entorno de *draw*. Causa raíz aislada por auditoría adversarial
   independiente (P4.1.2, Fable): `FRAME FBP=0xE0` alias físicamente,
   vía direccionamiento real de páginas GS (`FBW=8`, fila y=256 → página
   `0xA0+8·8=0xE0`), las filas 256-447 del buffer de película/display
   `FBP=0xA0` — cada frame en que el guest muestra ese buffer, su propio
   sprite de fade/UI opaco negro se rasteriza sin querer sobre ese
   `FRAME` erróneo y borra la mitad inferior del buffer que se está
   mostrando, justo antes de la presentación. `ZBUF` no se ve afectado
   (`ZMSK=1`, sin escrituras Z reales). Retracta la interpretación previa
   de P4.1.1B ("el buffer 0xA0 nunca recibe la mitad inferior de la
   subida") — la subida SÍ es completa y simétrica; lo que ocurre
   después la destruye. Validado 3/3 (P4.1.3): 0 draws con
   `FRAME=0xE0` en toda la corrida (antes: 100% de las presentaciones de
   `FBP=0xA0` mostraban la mitad inferior en negro puro, 52/52 en
   P4.1.1B); post-fix, 0/N corridas muestran ese patrón; entorno guest
   confirmado (`draw11` slot1 `FRAME=0x000`, `draw01` slot0 `FRAME=0xA0`
   sin cambio, `ZBUF=0xE0`/`ZMSK=1` sin cambio en ambos); `DISPFB2` de
   P4.1 sigue alternando `0x000`/`0x0A0` sin regresión; camino síncrono
   P3.14.2 confirmado activo en las 3 corridas. Checkpoint
   `FIX_CHECKPOINT_WITH_KNOWN_CAVEATS` — la corrupción tardía
   determinista de MPEG (≥picture 43) y el flicker general de UI (mismo
   mecanismo estructural, mejora esperada pero sin comparación visual
   A/B dedicada) quedan como residuales separados; no es un cierre
   global de BLOCKER_004. Documentación (no duplicada aquí):
   - `analysis/notes/BLOCKER_004_P411_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE.md`,
     `BLOCKER_004_P411R_P314_BASELINE_REPRODUCIBILITY.md`,
     `BLOCKER_004_P411B_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE_RETRY.md` —
     cadena de localización dinámica del defecto (P4.1.1/R/B), incluido
     el hallazgo y resolución de un bloqueo de entorno de lanzamiento
     ajeno al propio bug.
   - `analysis/notes/BLOCKER_004_P412_FABLE_FBPA0_PARTIAL_UPLOAD_ROOT_CAUSE_AUDIT.md` —
     auditoría adversarial que identificó la causa raíz exacta (P4.1.2).
   - `analysis/notes/BLOCKER_004_P413_SCEGSSETDEFDBUFFDC_DRAWENV_FRAME_FIX.md` —
     implementación del fix de una línea y validación 3/3 (P4.1.3).

9. `BLOCKER_004_p4110_scegssetdefdbuffdc_conditional_tail.patch`
   (convención B). Implementa la cola condicional original de
   `sceGsSetDefDBuffDc` (SDK real, ELF `0x101D70-0x101DF8`, recuperada por
   desensamblado estático en P4.1.8 y confirmada por oracle en vivo de
   PCSX2 original en P4.1.9): cuando `(interlace==1 && ffmode==1) ||
   interlace==0` (siempre cierto para el `g_gparam` fijo de DMC), la SDK
   parchea `disp[1].dispfb.FBP`, `draw01.FRAME.FBP` y `draw02.FRAME.FBP` a
   `(zbufAddr>>1)&0x1FF`, preservando todos los bits no-FBP — la HLE previa
   los dejaba siempre en `FBP=0` (el default de los helpers internos,
   nunca parcheado). `disp[0]`/`draw11`/`draw12` (patches 7 y 8) no se
   tocan: la cola original tampoco los toca. Regla expresada solo en
   términos de `zbufAddr`/`g_gparam` (semántica del SDK, no un caso
   especial de DMC). Validado 3/3 (P4.1.10) + 1 corrida adicional con el
   binario de producción limpio (sin instrumentación de diagnóstico
   compilada): contrato de RAM guest byte-exacto contra el oracle en las
   4 corridas (UI `DISPLAY={0,0x38}`/`DRAW={0x38,0}`, película post-`Main_init`
   `DISPLAY={0,0xA0}`/`DRAW={0xA0,0}`); 0 draws con `FBP=0xE0` (bug
   anterior) o `FBP=0x70` (valor SDK sin parchear por `Main_init`) en las 3
   corridas con traza; 0/164 muestras de VRAM cruda del buffer de película
   (`dispFbp=0xa0`) con corrupción sistemática en ninguna mitad; Memory
   Card, Language Select y video de advertencia (5 idiomas) completos y
   legibles en las 3 corridas. Checkpoint `FIX_CHECKPOINT_WITH_KNOWN_CAVEATS`
   — `PMODE`/`AMOD` sigue deferido, P4.2.1 (backpressure del ring ES de
   MPEG) independiente y sigue abierto; no es un cierre global de
   BLOCKER_004. Documentación (no duplicada aquí):
   - `analysis/notes/BLOCKER_004_P418_ASTRA_VISUAL_REGRESSION_TIMELINE_COMPARATIVE_AUDIT.md` —
     recuperación de la cola condicional por desensamblado estático (P4.1.8).
   - `analysis/notes/BLOCKER_004_P419_ASTRA_ORIGINAL_UI_DBUFF_CONDITIONAL_TAIL_ORACLE.md` —
     instrucciones de medición manual, oracle en vivo bloqueado en el
     momento de escritura (P4.1.9).
   - `analysis/notes/BLOCKER_004_P419_ADDENDUM_MANUAL_ORACLE_COMPLETION.md` —
     adenda documentando la medición manual posterior del usuario que
     completó el oracle sin reescribir el informe original.
   - `analysis/notes/BLOCKER_004_P410_SCEGSSETDEFDBUFFDC_CONDITIONAL_TAIL_PARITY_FIX.md` —
     implementación del fix, ledger de correcciones y validación 3/3+1
     (P4.1.10).

10. `BLOCKER_004_p423_p424_mpeg_movie_completion.patch` (convención B).
    Hace que el demux MPEG espere la finalización del callback guest antes
    de confirmar cada PES de vídeo (P4.2.3), y aplaza el flush del decoder
    hasta consumir el viBuf pendiente tras el fin de la fuente (P4.2.4).
    Contiene la lógica requerida por el baseline visual Q10.1. Las trazas
    y capturas opt-in añadidas durante la investigación P4.2.3/P4.2.4 se
    retiraron antes de crear el patch. Documentación:
    `analysis/notes/BLOCKER_004_P423_MPEG_DEMUX_CALLBACK_COMPLETION_OWNERSHIP_FIX.md`
    y `analysis/notes/BLOCKER_004_P424_MPEG_END_OF_STREAM_VIBUF_DRAIN_BEFORE_DECODER_FLUSH.md`.

11. `BLOCKER_004_q101_field_presentation.patch` (convención B). El
    presentador de memoria local ya construye todas las filas de DISPLAY;
    elimina el bob dependiente de paridad que duplicaba filas y desplazaba
    verticalmente el contenido completo. Validación objetiva y visual en
    `analysis/notes/BLOCKER_004_Q10_1_FIELD_PRESENTATION_FIX.md`.

12. `DEVSTATE_003_main_menu_checkpoint_v1.patch` (convención B). Sistema
    de checkpoint de desarrollo "Main Menu v1": formato de archivo de 12
    secciones (CORE/MEM/MMIO/SCHED/GS/IOP/SIF_RPC/CD/MC/AUDIO/PAD/MPEG,
    cada una versionada y con CRC-32 propio), validador de punto seguro en
    el límite de `EeScheduler::run()`, arranque en frío vs. restauración
    (`DMC_DEVSTATE_LOAD=<ruta>`) sin ejecutar código guest entre la
    restauración y la reanudación del scheduler, solicitud de guardado real
    vía F9 (diagnóstico de desarrollo, no un mecanismo de producción para el
    jugador), e identidad de proceso (ELF SHA-256 + build id) para rechazar
    checkpoints incompatibles. Incluye los self-tests de round-trip,
    determinismo, orden de carga y rechazo de formato. Validado end-to-end
    en una sesión en vivo real: SAVE completo (12/12 secciones, CRC válidos)
    y LOAD en un proceso completamente nuevo con Main Menu visible,
    interactivo y con continuidad de subsistemas confirmada; equivalencia
    COLD vs. RESTORED verificada hasta el bloqueador preexistente de NEW
    GAME (sin relación con este patch). Documentación completa (no
    duplicada aquí):
    - `analysis/notes/DEVSTATE_001_MAIN_MENU_CHECKPOINT.md` y
      `DEVSTATE_001A_MAIN_MENU_SAFEPOINT_FEASIBILITY.md` — viabilidad y
      elección del punto seguro de Main Menu.
    - `analysis/notes/DEVSTATE_002_CHECKPOINT_SERIALIZATION_DESIGN.md` —
      diseño del formato y clasificación de cada campo mutable
      (SERIALIZE_EXACT/LOGICAL/RECONSTRUCT/RESET_SAFE/FORBIDDEN_HOST_STATE).
    - `analysis/notes/DEVSTATE_003A_CHECKPOINT_CORE_IMPLEMENTATION.md` —
      implementación de CORE/MEM/MMIO y el validador de punto seguro base.
    - `analysis/notes/DEVSTATE_003B_SCHED_GS_SAVE_BOUNDARY.md` —
      secciones SCHED/GS, mecanismo real de solicitud de guardado (F9) y
      primer SAVE real validado.
    - `analysis/notes/DEVSTATE_003C_COMPLETE_HLE_AND_COLD_LOAD.md` —
      secciones IOP/SIF_RPC/CD/MC/AUDIO/PAD/MPEG, arranque en frío vs.
      restauración, y la sesión de validación en vivo completa (TEST A-E).
    - `analysis/notes/DEVSTATE_003_CHECKPOINT_PROMOTION.md` — nota de
      promoción: cómo se aisló este patch del árbol de vendor (que
      contenía además trabajo ya versionado en los patches 8/9/11 y
      diagnóstico INPUT_001 no relacionado), verificación de reproducción
      determinista desde el commit real de upstream, y estado final.

    **Exclusión deliberada**: `Pad.cpp` en el árbol de desarrollo contiene
    además instrumentación de diagnóstico `INPUT_001` (gateada por
    `DMC_INPUT001_TRACE`, ya documentada como temporal en el propio código
    — "Remove after input arbitration fix is validated"), no relacionada
    con el checkpoint y no validada como parte de esta fase. Ese
    diagnóstico se excluyó explícitamente de este patch a nivel de hunk;
    permanece como cambio local no versionado, pendiente de su propia
    decisión de promoción o retiro.

13. `DEVSTATE_003D_checkpoint_compatibility_id.patch` (convención B).
    Introduce el formato v2 con `checkpointCompatId` estricto derivado de
    versión ABI, formato e ID/versiones de las doce secciones requeridas;
    conserva `executableBuildId` solo para procedencia. Valida el mismo
    checkpoint tras un relink de diagnóstico no semántico, con Main Menu e
    input funcionales. Causa, pruebas y límites:
    `analysis/notes/DEVSTATE_003D_CHECKPOINT_COMPATIBILITY_ID.md`.

14. `GAMEPLAY_001D_001G_cdmodule_mode2_sound_abi2.patch` (convención B).
    HLE de `CDMODULE.IRX` (`SLES_503.58`) derivado del binario del IRX, sin
    constantes por recurso: `fno=2 mode&2` (cabecera + descriptores tipo 0/3
    EE, tipo 1 IOP con copia secundaria a `SdtAddr+0x2000`, tipo 2 SPU con
    registro VAB), `fno=1` (`SdtAddr`), `mode=1` no alineado con DMA y
    respuesta redondeados a 16 (`0x118`), `mode&8` (`TsndPortInit` y selección
    de slots, `0x1B9`), `fno=8` (`EE_TransSize`) y el segundo servidor
    `sid=0x87654321 fno=0x100` (`SeReplaceProcess`). El estado persistente de
    CDMODULE cambia, por lo que sube `kCheckpointRuntimeAbiVersion` y
    `kIopSectionVersion` a 2: los checkpoints ABI 1 se rechazan. Validación
    contra oráculos ORIGINAL (14/14 `recv`, cuatro efectos de `0x103`):
    `analysis/notes/GAMEPLAY_001E_CDMODULE_MIXED_EE_IOP_SPU.md`,
    `analysis/notes/GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md` y
    `analysis/notes/GAMEPLAY_001_MAIN_MENU_TO_FIRST_PLAYABLE_FRAME.md` (001C/001D).

15. `GAMEPLAY_001I_vif1_tte_all_tag_ids.patch` (convención B). Corrección
    general de runtime, no específica de DMC: con `CHCR.TTE=1` el DMAC envía
    al VIF los 64 bits altos (dos VIFcodes) de **cada** DMAtag antes de su
    payload, también para REF/REFS/REFE. El runtime fijado solo los enviaba
    para cnt/next/call/ret/end y sin consultar TTE. Además, `sceDmaSend`
    conserva el `CHCR.TTE` configurado por el juego en el registro del canal.
    Misma semántica que upstream `ran-j/PS2Recomp` `75d729c` (PR #244); solo
    se porta esta corrección, sin actualizar el resto de upstream. Incluye
    tests (`ps2xTest/src/ps2_memory_tests.cpp`): REF con TTE, TTE desactivado,
    `sceDmaSend` conservando TTE; los tres tests VIF1 previos que dependían del
    comportamiento anterior pasan a `CHCR=0x144`. Causa raíz, evidencia y
    validación: `analysis/notes/GAMEPLAY_001H_VIF1_TTE_ROOT_CAUSE.md` y
    `analysis/notes/GAMEPLAY_001I_TTE_PROMOTION_ADD_SUB_VF0.md`.

16. `GAMEPLAY_001J_vu0_vf0_hardwired.patch` (convención B). Corrección
    general de runtime y recompilador, no específica de DMC: VU0 `vf0` está
    cableado a `(0,0,0,1)` en hardware. `R5900Context` se construye a cero, por
    lo que los contextos de `StartThread` y de invocaciones (`queueInvocation`,
    `invokeCurrent`, `invokeCurrentSequence`) nacían con `vf0 = 0`. El parche
    restablece `vf0`/`vi0` en esos puntos y al restaurar contextos de checkpoint
    (`readR5900Context`; sin cambio de formato), y el recompilador restaura `vf0`
    tras cualquier escritura traducida a `ctx->vu0_vf[0]` (equivale a descartarla;
    en `SLES_503.58` solo afecta a `atari_check_4` y `atari_check_4R`). No modifica
    `ps2_runtime.h`. Tests: escrituras a `vf0` descartadas, contexto de `StartThread`
    y restauración de checkpoint. Evidencia y equivalencia con el experimento previo:
    `analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md`.

17. `GAMEPLAY_001J_tsnddrvm_xag_service.patch` (convención B). Servicio IOP
    `TSNDDRVM` para el driver de sonido de Devil May Cry (`TSNDDRVM.IRX`,
    SHA-256 `c00b17f0…31fd`), registrado solo en el perfil `devil-may-cry-pal`.
    El perfil TSNDDRV de RECVX queda intacto. Reconstruido del propio IRX:
    - SID 0, `fno` 0: cola de comandos empaquetados (longitudes de los
      empaquetadores EE).
    - SID 1, `fno` 1/2: `XagChkStandby`/`XagChkPlay`.
    - Estado de canal XAG 0/1/2/3: `TsndInitXag`, `XagSetBuff`,
      `XagSetSkip*`, `XagStandby2`, `XagStart` y `XagStop`.
    - Validación de `XagControl`.
    - Duración del fragmento en tiempo emulado.
    - Salida audible: lee el fragmento de la ISO, lo decodifica (SPU-ADPCM) y lo
      envía al host. El audio suena a velocidad real, sin sincronizar con un
      juego más lento que el tiempo real (limitación conocida).

    `IopHost` gana tres métodos virtuales con implementación por defecto:
    `vsyncTick`, `streamPcm` y `stopPcmStream`. `iop_host.h` no lo incluye el
    código generado. Tests en `ps2_iop_tests.cpp`. Documentación:
    `analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md` (secciones
    TSNDDRVM fase 1, 2a y 2b).

18. `GAMEPLAY_001J_checkpoint_save_path_and_trigger.patch` (convención B).
    Herramientas de checkpoint:
    - `PS2X_CHECKPOINT_SAVE_PATH` elige el destino de F9 y nunca sobrescribe
      (añade un sufijo `_N`).
    - `PS2X_CHECKPOINT_TRIGGER_FILE` permite pedir el mismo guardado sin
      teclado, creando ese archivo.

    No cambia el formato. Se usó para crear
    `dmc_checkpoint_mainmenu_abi2_tsnd_v1.dmck`. Documentación: la misma nota
    de GAMEPLAY_001J.

19. `GAMEPLAY_001K_vu1_native_dispatch.patch` (convención B). Ejecución de
    microprogramas VU1 compilados por adelantado, con el intérprete como
    referencia y fallback:
    - `vu/ps2_vu1_native.h`: soporte genérico del código generado por
      `tools/vu1_replay/gen_vu1c.py` (normalización, flags FMAC, Q, clip,
      XGKICK perezoso, redondeo y registro de programas).
    - `ps2_vu1_native_dispatch.inc`, incluido solo por `ps2_runtime.cpp`:
      despachador de `MSCAL`/`MSCNT`. `PS2X_VU1_NATIVE` sin definir mantiene la
      ruta original; `interpreter`, `native` y `verify` (el intérprete es
      autoritativo y el código compilado se compara campo a campo, todo
      `VU1State` incluido). `PS2X_VU1_VERIFY_STRICT=1` detiene el proceso
      (código de salida 3) tras informar de la primera divergencia; sin él,
      Verify registra y continúa. Diagnóstico opcional: `PS2X_VU1_PATH1_HASH`,
      `PS2X_VU1_STATS_SEC` y `PS2X_VU1_TRACE_CALLS`.
    - Rollback completo (estado, memoria de datos y PATH1 retenido) ante
      `Budget`/`Fault`/rechazo; reinicio del planificador del intérprete antes
      de que continúe tras una llamada compilada; offset de ciclos para que
      `state.cycles` coincida con el del intérprete.
    - `ps2_memory.cpp`: observador opcional de paquetes PATH1.

    No modifica `ps2_vu1.h` ni ninguna cabecera incluida por el código
    generado. Sin programas compilados registrados se comporta como el
    intérprete. Documentación y validación:
    `analysis/notes/GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md`.

20. `GAMEPLAY_001L_ipu_idec_spr_dma.patch` (convención B). IPU y los canales
    DMA que lo rodean, ejecutados de forma síncrona:
    - `ipu/ps2_ipu.{h,cpp}` (cabecera privada, no la incluye el código
      generado): FIFO de entrada y salida, `BCLR`, `IDEC` (salida RGB32;
      MPEG-2 intra, tablas B.14/B.15, IDCT entera de referencia y CSC del
      IPU), `FDEC`, `SETIQ`, `SETVQ`, `SETTH` y `IPU_CTRL.RST`; D4 toIPU
      (normal y cadena de origen, con tags leídos solo cuando el IPU necesita
      datos), D3 fromIPU (normal) y D8 fromSPR (normal e intercalado con
      `D_SQWC`). `VDEC`, `BDEC`, `CSC`, `PACK` y los modos IDEC que no usa
      DMC (`OFM`, `DTD`, `SGN`, `DTE`, `AS`, `QST`, `MP1`, umbrales de
      `SETTH`) se notifican como error, sin salida ni finalización ficticia.
    - `ps2_memory.cpp`: registros `0x10002000-0x1000203F`, FIFO de entrada
      por `sq` a `0x10007010` y escrituras de `CHCR` de D3, D4 y D8. El
      estado vive en `ps2_memory.cpp` (sin cambios en `ps2_memory.h`).
      `IPU_CTRL.RST` se borra solo tras el reset (antes se leía de vuelta).
    - `sceDmaRecvI`: semántica de libdma (MADR salvo `0xFFFFFFFF`, QWC y
      `CHCR` con `MOD=intercalado`, `DIR=0`, `STR`); solo fromSPR.
    - `sceIpuSync`: el modo 1 devuelve `BUSY`; el modo 0 informa si el IPU
      sigue ocupado en lugar de darlo por terminado.
    - `sceIpuInit`: las direcciones de `setD4_CHCR` y de las tablas IQ/VQ son
      configurables (`ps2_ipu::setLibIpuInitLayout`); por defecto, las que
      ya usaba el stub. DMC fija las suyas en `runtime/dmc_overrides.cpp`.

    Tests en `ps2_ipu_tests.cpp`; dos expectativas de
    `ps2_runtime_expansion_tests.cpp` pasan a `IPU_CTRL = 0` tras el reset.
    Documentación: `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`.

21. `GAMEPLAY_001L_sif_rpc_iop_server_handles.patch` (convención B). Separa los
    servidores RPC del IOP gestionados por HLE de la RAM del EE:
    - `SifBindRpc` a un SID que ningún servidor EE ha registrado ya no toma un
      descriptor de `rpcAllocServerAddr` (pool `0x01F10000` en RDRAM, que se
      ponía a cero al vincular y se escribía en cada `SifCallRpc`). El
      descriptor vive en `RpcServerState::hle` y `cd->server` recibe un handle
      del espacio IOP (`0x1C1F0000 + n·0x80`, nunca una dirección de RDRAM;
      distinto de cero, así que los bucles de bind siguen funcionando).
    - `SifCallRpc` resuelve el servidor solo a través del registro (SID
      vinculado y, si no, la entrada que nombra `cd->server`). Un
      `cd->server` desconocido ya no se desreferencia.
    - Los servidores registrados en el EE (`SifRegisterRpc`) conservan su
      descriptor en RAM del EE, esté donde esté.
    - Checkpoint: formato sin cambios. Al cargar, las entradas antiguas cuyo
      `sd_ptr` es exactamente un hueco ya asignado del pool de RDRAM
      (`slot < g_rpc_server_index`) se vuelven a vincular a un handle IOP;
      los clientes lo toman en su siguiente llamada.
    - `ps2_debug_panel.cpp` muestra el descriptor del runtime para estos
      servidores.
    - Tests en `ps2_sif_rpc_tests.cpp` (3 nuevos y la expectativa del
      provisional pasa al rango IOP).

    `rpcAllocServerAddr`/`rpcAllocPacketAddr` siguen existiendo para
    `IopHost::allocateIopHandle` (solo los usa `cri_dtx`, que DMC no carga).
    Documentación: `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`
    (sección 11).

22. `GAMEPLAY_001L_dma_chain_walk_budget.patch` (convención B). Recorrido de
    cadenas DMA de origen (VIF0, VIF1, GIF) sin el límite fijo de 4096 tags:
    - Antes se procesaban como mucho 4096 tags y el resto de la cadena se
      descartaba en silencio. En la oficina de DMC las cadenas VIF1 miden
      9 248-16 620 tags por fotograma, así que se perdía entre el 55 % y el
      75 % de la geometría (personajes y escenario cercano incluidos).
    - Ahora la cadena se recorre hasta su tag de fin (`refe`, `end`, `ret`
      con la pila vacía, o IRQ con `TIE`). Los ciclos se detectan de forma
      exacta: el mismo tag visitado con la misma pila de `CALL` (`ASP`,
      `ASR0`, `ASR1`). El presupuesto de seguridad es de 2^18 tags (16 veces
      la cadena más larga medida) y solo acota cadenas acíclicas
      patológicas.
    - Un ciclo, un presupuesto agotado, un `CALL` con `ASP = 2` o un tag
      fuera de memoria se informan con `RUNTIME_ERROR`. No se encola nada y
      `STR` queda activo: una transferencia incompleta nunca se presenta
      como terminada.

    Tests en `ps2_memory_tests.cpp`: cadena de 10 000 tags completa, 5 000
    llamadas a un mismo subprograma (no es un ciclo) y los cuatro casos de
    error. Documentación: `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`.

23. `GAMEPLAY_001L_vu0_clip_div_ftoi_semantics.patch` (convención B).
    Semántica de tres instrucciones VU0 en modo macro, en el traductor
    (`vu_translator.cpp`, `vu_translation_helpers.cpp`), tomada del
    intérprete de PCSX2 (`VUops.cpp`: `_vuCLIP`, `_vuDIV`, `floatToInt`):
    - `VCLIPw`: compara `x`, `y`, `z` con `|w|` sobre los bits IEEE
      (signo-magnitud). Bits `+x 0x01`, `−x 0x02`, `+y 0x04`, `−y 0x08`,
      `+z 0x10`, `−z 0x20`; un `w` desnormal cuenta como el mayor desnormal.
      Antes el orden de los bits estaba invertido (`−x` en el bit 0) y se
      comparaba con `w` en lugar de `|w|`, así que un punto con `w < 0` salía
      marcado en casi todos los planos.
    - `VDIV`: operandos por `vuDouble`. Una división entre 0 da
      `±0x7F7FFFFF` según el XOR de los signos (antes daba `0`), y el
      cociente se satura igual que en PCSX2.
    - `VFTOIn`: `|valor| ≥ 2^31` (también `Inf` y `NaN`) satura a
      `0x7FFFFFFF` o `0x80000000` según el signo. Antes `cvttps` devolvía
      siempre `0x80000000`.

    `VSQRT`, `VRSQRT` y la falta de saturación de desbordamiento en
    `VADD`/`VMUL` no cambian.

    Con el mismo TOML, regenerar cambia 15 cuerpos de DMC. Pruebas:
    - Test de emisión en `code_generator_tests.cpp`, con las palabras
      reales `vclipw.xyz`, `vdiv` y `vftoi4`.
    - Arnés offline que ejecuta los cuerpos generados frente a un modelo
      PCSX2 y a un oráculo matemático de `CLIP`, descrito en
      `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`.

24. `GAMEPLAY_001L_vif_v45_unpack_fix.patch` (convención B). `UNPACK V4-5` de VIF1
    (`ps2_vif1_interpreter.cpp`): el formato RGBA 5:5:5:1 de 16 bits se expande
    como en PCSX2 (`Vif_Unpack.cpp`, `UNPACK_V4_5`): `R`, `G` y `B` `<< 3` (0–248) y `A`
    al bit 7 (0/0x80).
    - Antes los campos se escribían sin desplazar (0–31 y 0/1).
    - DMC guarda ahí los pesos de skinning (5 bits, suma 31) y su programa VU1 los
      escala por 1/248. Con valores 8 veces menores, los vértices de la vía mezclada
      colapsaban hacia el origen del mundo y formaban polígonos gigantes: la cuña
      negra de la oficina y una Trish deformada.
    - No cambia ningún otro formato, ni el tratamiento de máscara/`ROW`: igual que
      en PCSX2, `V4-5` no suma `ROW`.

    Tests en `ps2_memory_tests.cpp`:
    - `0x0000`, `0xFFFF`, `0x001F`, `0x03E0`, `0x7C00`, `0x8000`;
    - tres valores reales de pesos del modelo;
    - un caso con `STCYCL CL=5 WL=1` que comprueba la posición final en la memoria VU1.

    Documentación: `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`,
    sección 16.

25. `GAMEPLAY_001L_mpeg_stub_drained_without_ffmpeg.patch` (convención B).
    `Kernel/Stubs/MPEG.cpp`: el sustituto del decodificador MPEG para builds sin FFmpeg
    (`PS2X_ENABLE_FFMPEG=OFF`) recibe `drained()`, que devuelve siempre `true`.
    - El parche 10 (BLOCKER_004 p423/p424) añadió `drained()` solo a la clase con FFmpeg, y tres
      condiciones de fin de película lo llaman sin `#if`. Sin FFmpeg el runtime no compilaba.
    - Sin decodificador no hay nada en búfer ni ningún vaciado de fin de flujo pendiente, así que el fin
      de película depende solo de los bytes ES consumidos, como antes de P4.2.4 y como en upstream.
    - Con FFmpeg el código no cambia: el preprocesado es idéntico token a token y `MPEG.obj` es idéntico
      byte a byte.
    - Validación: 450 tests y los mismos 25 fallos preexistentes, tanto con FFmpeg ON como OFF.
      Documentación: `analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md`, sección 19.

26. `VISUAL_001_hle_libgraph_display_env.patch` (convención B). `Kernel/Stubs/GS.cpp`: los HLE de
    `sceGsSetDefDispEnv`, `sceGsSetDefDBuffDc` y `sceGsSetDefDBuff` calculan `PMODE`, `SMODE2` y `DISPLAY` con
    las reglas de libgraph y el modo de vídeo que `sceGsResetGraph` guarda en `g_gparam`.
    - Antes: `DISPLAY` fijo (DX 636, DY 32, MAGH 0, `w−1`, `h−1`) y `PMODE` 0x8007 para cualquier modo de vídeo.
      En DMC (PAL, entrelazado, campo, 512×224) daba DX 636, DY 64 (con los +32 del juego), MAGH 0, DW 511 y
      DH 223, frente a DX 656, DY 104, MAGH 4, DW 2559 y DH 447 en PCSX2.
    - Reglas (desensamblado de `sceGsSetDefDispEnv` en `SLES_503.58`, 0x1002E8): `PMODE` 0x66; `SMODE2`
      2/1/3 (progresivo, FRAME, FIELD); `MAGH = (w+2559)/w − 1`, `DW = (MAGH+1)·w − 1`; bases DX 636/656 y
      DY 50/72 (entrelazado) o 25/36 (progresivo) para NTSC/PAL; `DH = 2h−1` en modo campo y `h−1` en los
      demás. Con otro `omode` no se escribe `DISPLAY`, como en el original.
    - Se conservan los `DISPFB` de P4.1/P4.1.10. `sceGsSetDefDispEnv` escribe además `PMODE`, `SMODE2` y
      `BGCOLOR`, como el original. `sceGsSetDefDBuff` no está en este ELF; usa las mismas reglas por analogía
      con `sceGsSetDefDBuffDc` (inferencia).
    - Tests: 3 nuevos (seis modos PAL/NTSC, `omode` desconocido, caso DMC contra PCSX2) y el test de
      `sceGsSetDefDBuffDc` pasa a comprobar `DW = ancho·(MAGH+1)` en modo FRAME NTSC.
    - Depende del parche 27: con el presentador anterior, `DH = 2h−1` haría leer 448 filas de un buffer de
      campo de 224.
    - Los checkpoints existentes guardan las estructuras de display creadas en el arranque con el HLE
      anterior, y `g_gparam` no forma parte del checkpoint; el cambio solo se aplica tras un arranque en frío.
      Documentación: `analysis/notes/VISUAL_001_LETTERBOX_BAND.md`.

27. `VISUAL_001_pcrtc_circuit_presentation.patch` (convención B). `gs/gs_cpu_backend.cpp`: composición de
    los dos circuitos del PCRTC según `DISPLAY` y `SMODE2`.
    - Por circuito: ancho `(DW+1)/(MAGH+1)` y `DH+1` líneas de ráster. En modo campo (`SMODE2` = 3) se leen
      `(DH+1)/2` filas y cada fila cubre dos líneas; en los demás modos, una fila por línea (el caso de q101,
      buffers FRAME de 448 filas, no cambia).
    - Los circuitos se colocan en `DX/DY` dentro de la unión de ambos, con la mezcla `PMODE` de antes
      (`ALP`/`MMOD`, `SLBG`, `BGCOLOR`).
    - Corrige la banda verde (el circuito 1 leía 64 filas desde FBP 504 y daba la vuelta a FBP 0) y la franja
      desplazada (el circuito 1 se pintaba en la fila 0). La salida de DMC pasa de 512×224 a 512×448.
    - No se entrelazan campos ni se desplaza por paridad: el frame llega al presentador de forma asíncrona
      respecto al swap del juego, y la paridad del VSync en ese momento no identifica el campo del buffer.
    - Tests: 5 nuevos (filas de campo y posición `DY` sin vuelta de VRAM, dos circuitos en `DX/DY` con
      mezcla y `SLBG`, 448 líneas en modo campo, sin mezcla con el campo anterior, FRAME lee todas las filas).
      El test preexistente «line-doubles interlaced field output» usaba `SMODE2` = 1 (FRAME) con el
      comentario «field mode»; pasa a `SMODE2` = 3 y ahora pasa.
    - Validación: 458 tests, 24 fallos preexistentes (25 antes; ninguno nuevo).
      Documentación: `analysis/notes/VISUAL_001_LETTERBOX_BAND.md`.

28. `PERF_001_gs_bilinear_zero_fraction.patch` (convención B). `gs/gs_cpu_backend.cpp`, `SampleTexture`: cuando
    las dos fracciones del filtrado bilineal son exactamente 0, devuelve el texel `c00` sin leer los otros tres.
    - Equivalencia exacta: `lerpChannel(c00, …, 0, 0)` calcula `c00 + d·0 = c00` en cada canal (`c` en 0..255,
      `d` finito); `lround` y `clampU8` lo devuelven igual. `samplePoint` solo lee (wrap, VRAM, CLUT, TEXA).
      Las fracciones NaN o infinitas siguen el camino general. No cambian la fórmula, `lroundf` ni la tabla de
      lectores.
    - Tests:
      - corpus diferencial de 168 casos (6 PSM, CLUT CT32/CT16, 4 modos de clamp, fracciones cero, casi cero
        y grandes, bordes, TEXA, TFX, mezcla, triángulos STQ). Sus hashes de VRAM se registraron con el runtime
        anterior y deben coincidir exactamente;
      - bilineal en el centro del texel igual al muestreo puntual;
      - una mutación del atajo hace fallar ambos.
    - Validación: 460 tests, los mismos 24 fallos preexistentes.
    - Oficina de DMC (VSync 16500–17000, `native`, sin sondas): 6,42 → 6,76 VSync/s (−7,9 ms por VSync).
      Documentación: `analysis/notes/PERF_001_BASELINE.md`, sección 10.

29. `GAMEPLAY_002_checkpoint_gameplay_safe_point.patch` (convención B). Checkpoints durante el gameplay sin
    relajar la fidelidad: dos condiciones del punto seguro rechazaban estados que ya se serializan enteros.
    - `cdmodule.cpp`: el gate exige el stream de película agotado (`alive = 0`, el mismo predicado que
      `fno=0xD`), como fija el diseño de DEVSTATE_002, en lugar de `active = 0`. DMC no envía `fno=0xC` al
      terminar una película, así que la sesión agotada sigue `active` hasta el siguiente `fno=9`; sus cinco
      campos se serializan y no hay handles del host entre RPC.
    - `gs_frontend.cpp`: `checkpointIdle` ya no rechaza vértices en cola. `m_vtxCount`, `m_vtxIndex` y los 6
      vértices se serializan campo a campo; tras un kick de TRISTRIP/TRIFAN/LINESTRIP el GS retiene 1–2
      vértices hasta el siguiente `PRIM`. Solo se rechaza un recuento fuera de rango.
    - `EeScheduler.cpp`, opt-in: `PS2X_CHECKPOINT_DEFER_VSYNCS=N` mantiene la petición pendiente mientras la
      validación (de solo lectura) la rechace y la reintenta en cada frontera durante N VSync;
      `PS2X_CHECKPOINT_AT_VSYNC=T` + `PS2X_CHECKPOINT_AT_VSYNC_PATH` piden un guardado al llegar al tick T, sin
      sobrescribir. Sin las variables, el comportamiento es el anterior.
    - Registro de `[CKPT:DEFER]` (solo log): el primer rechazo y después como máximo una línea cada 60 VSync,
      con `skipped=` (rechazos no impresos desde la línea anterior). La lógica y los tiempos de guardado no cambian.
    - Formato y ABI sin cambios: mismo `checkpointCompatId`; los checkpoints existentes siguen cargando.
    - Tests: 2 nuevos (el GS restaurado con 1–2 vértices en cola dibuja exactamente lo mismo que el original
      y distinto de un GS sin la cola; CDMODULE rechaza un stream con bytes pendientes, acepta el agotado y
      guardar → restaurar → guardar es idéntico byte a byte). 462 tests, los mismos 24 fallos preexistentes.
    - Validación en DMC: guardado en la oficina (tick 16387, `vtxCount = 2`, película 0x232 agotada) que antes
      se rechazaba; dos restauraciones en procesos nuevos guardadas en el tick 16700 son idénticas entre sí y
      a la ejecución original en 11 de 12 secciones (MEM, MMIO, GS, SCHED, IOP…); en CORE solo difiere el
      contador de contabilidad `VU1State.cycles`.
      Documentación: `analysis/notes/GAMEPLAY_002_FIRST_PLAYABLE_DIAGNOSIS.md`, sección 12.

30. `GAMEPLAY_003_vu0_macro_mac_flags.patch` (convención B). Las instrucciones FMAC de COP2 en modo macro
    actualizan `vu0_mac_flags`, que antes ninguna instrucción traducida escribía. `CFC2 $vi17` leía siempre 0, así
    que `atari_check_4`/`atari_check_4R` (test rayo-triángulo de DMC) rechazaban todos los triángulos y Dante
    atravesaba el suelo al saltar.
    - `ps2xRuntime/include/ps2_vu0_mac.h` (nuevo): semántica de `VU_MAC_UPDATE` de PCSX2, solo flags.
      - Por componente escrito: S = signo; ±0 → Z; subnormal → Z|U; exponente 255 → O.
      - Los componentes no escritos se borran; OPMULA/OPMSUB conservan los bits de w.
      - No altera los valores de los resultados.
    - `code_generator.cpp` (`translateVUInstruction`): tras ADD/SUB/MUL/MADD/MSUB (bc/q/i y acumulador A) y
      OPMULA/OPMSUB, añade `ctx->vu0_mac_flags = ps2Vu0MacUpdate(...)` sobre el destino ya escrito (`vf[fd]` o
      `ACC`, con su máscara).
      - Va antes del descarte de la escritura en `vf0` (parche `GAMEPLAY_001J_vu0_vf0_hardwired`).
      - MAX/MINI, ABS, MOVE/MR32, FTOI/ITOF, CLIP, DIV/SQRT/RSQRT, NOP y las operaciones enteras no lo tocan.
    - `function_emitter.cpp` / `ps2_recompiler.cpp`: el `#include "ps2_vu0_mac.h"` se emite solo en los ficheros
      que lo usan; el resto del código generado queda idéntico.
    - Tests: 5 nuevos.
      - Oráculo copiado de `VU_MAC_UPDATE` y `applyBinaryMACOp`: 12 288 casos, valores especiales y las 16
        máscaras.
      - Bits por componente.
      - El escenario de `atari_check_4`.
      - Emisión con palabras reales (`vmul.x`, `vsubq.x`, `vsubx.w $vf0`, `vopmula`, `vopmsub`, y sin emisión
        en `vdiv`/`vnop`/`vclip`/`vitof`/`vftoi`/`cfc2`).
      - Cobertura exacta de los códigos de ambas tablas.
      - Una mutación (orden de componentes) hace fallar los tests.
      - 467 tests, los mismos 24 fallos preexistentes.
    - Regeneración controlada en carpetas temporales con el traductor sin y con el cambio.
      - Cambian exactamente 43 ficheros, todos con FMAC de COP2, y el cambio es solo aditivo: 395 sentencias MAC y
        el `#include`.
      - Solo esos 43 se integraron; la compilación incremental recompiló 43 TU.
    - Validación en DMC (`g002_castle_entry.dmck`):
      - el rayo de suelo de `Get_height_pl` impacta el triángulo `0x010A17E0` con t = 0,5, como PCSX2 s09;
      - el bloque de suelo queda en h = −3527, nodo `0x1001`, normal (0, 1, 0);
      - Dante salta (TRIÁNGULO) y aterriza en y = −3527.
      - Prueba manual del usuario desde el mismo checkpoint: Dante camina, corre, salta y aterriza sobre el suelo;
        el fallo de atravesarlo no se reproduce. No valida todo el sistema de colisiones.
      Documentación: `analysis/notes/GAMEPLAY_003_JUMP_COLLISION_DIAGNOSIS.md`, sección 8.

31. `PERF_002_vu1_exactflags_signbit.patch` (convención B). Rendimiento, sin cambio de semántica: `vu1c::exactFlags`
    (y `productSticky`, que la usa) obtiene el signo de `long double` sin `std::signbit`. Con MSVC/UCRT,
    `std::signbit(long double)` es una llamada no inlineable a `_ldsign` de `ucrtbase`, que costaba el 4,1 % del hilo
    del juego en la cinemática del castillo.
    - `ps2xRuntime/src/lib/vu/ps2_vu1_native.h`: plantilla `vu1c::signBit`. Si el tipo es IEEE-754 binary64
      (`sizeof == 8`, `is_iec559`, `digits == 53`, como `long double` en MSVC x64), devuelve el bit 63 mediante
      `std::bit_cast<uint64_t>`; en otros modelos usa `std::signbit`. Un `static_assert` fija la premisa en MSVC x64.
      El signo es el mismo en todas las clases (±0, subnormal, normal, Inf, NaN con cualquier carga útil).
    - El intérprete VU1 (`normalizeFmacExactResult`) no cambia: es la referencia del modo verify.
    - Solo la incluyen `ps2_runtime.cpp` y la unidad VU1 compilada; ningún fichero EE generado.
    - Tests: 3 nuevos (`PS2VU1NativeExactFlags`) contra la implementación anterior copiada como oráculo.
      - Casos dirigidos por clase y signo, los 2 048 exponentes y 4 M de patrones aleatorios más 2 M de productos
        `float × float`, con 0 diferencias en flags y valor.
      - Una mutación (bit 62) los hace fallar.
      - 470 tests, los mismos 24 fallos preexistentes.
    - Ensamblador: `exactFlags`/`productSticky` pasan de `call [__imp__ldsign]` a `movq` + `shr 63`, sin llamadas.
    - Validación en DMC (`g002_castle_entry.dmck`):
      - `PS2X_VU1_NATIVE=verify` en los VSync 26640–27176: 362 767 llamadas comparadas, 0 diferencias, con las 15
        entradas compiladas ejecutadas;
      - serie A/B/B/A en los VSync 27000–27500, con la misma carga: VU1 de 95,4 a 83,1 ms por VSync; relación
        VU1/(PATH1+resto) de 0,813 a 0,725; +5,2 % de VSync/s frente a la A con los mismos controles.
      Documentación: `analysis/notes/PERF_002_CASTLE_BASELINE.md`, sección 13.

32. `PERF_003_gs_zte_depth_test_enable.patch` (convención B). Fidelidad del GS: el rasterizador CPU ignoraba
    `TEST.ZTE`. Con `ZTE=0`, el test de profundidad está desactivado: todos los píxeles pasan, contenga lo que contenga
    ZTST, y no se escribe el Z-buffer (manual del GS; en PCSX2, `GSState::FlushPrim` y `GSRendererSW` fuerzan ZTST
    ALWAYS y enmascaran la Z).
    - Antes, ZTST=NEVER descartaba el dibujo aunque ZTE fuera 0, y con otros ZTST se escribía la Z.
    - `ps2xRuntime/src/lib/gs/gs_cpu_backend.cpp`, `WritePixel`: con `ZTE=0`, el método es ALWAYS y no se escribe
      la Z. No hay casos especiales para DMC ni cambios en VU, GIF, DMA, texturas, lectores de VRAM ni temporización.
    - Tests: 11 en `PS2GSDepthTestEnable`, con expectativas del manual y de PCSX2:
      - ZTE=0 con los cuatro ZTST; ZTE=1 con NEVER, ALWAYS, GEQUAL y GREATER;
      - ZMSK, FBMSK, AFAIL y DATE;
      - conservación de la Z en sprite, triángulo y línea;
      - formatos Z32, Z24, Z16 y Z16S, y bits no escribibles de CT24.
      - Sin la corrección fallan 3. Suite: 481 tests, los mismos 24 fallos preexistentes.
    - Validación con GS Replay (captura del castillo `cap2`, VSync 27100–27101):
      - con ZTE forzado a 1, coincide con la captura;
      - la primera divergencia es el primer lote con ZTE=0 (sprite, `TEST=0x1003`);
      - la imagen presentada es idéntica; la VRAM final difiere en 392 bytes, todos de alfa, y nunca en la profundidad;
      - es determinista.
      - En DMC son 16 lotes por cada 2 VSync que componen un oscurecimiento sustractivo (en esta ventana vale 0).
    - Coste: +8–10 % del tiempo del GS en esa captura, concentrado en esos 16 lotes.
    - No corrige el recorte de Z al máximo del formato ni el DATE con framebuffer CT24, que se registran aparte.
      Documentación: `analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md`, sección 15.

33. `PERF_003_gs_vram_dispatch_function_pointers.patch` (convención B). Rendimiento del GS, sin cambio de
    comportamiento: las tablas de acceso a VRAM por PSM del rasterizador CPU (`m_readVramFuncs`/`m_writeVramFuncs`)
    pasan de `std::function` a punteros a función con las mismas firmas.
    - `ps2xRuntime/include/runtime/gs/gs_cpu_backend.h`: solo cambian los alias `ReadVramFunc`/`WriteVramFunc`. El
      constructor las sigue rellenando con las mismas funciones libres de `GSMem` (las 64 entradas, con
      `ReadNull`/`WriteNull` por defecto), y `ReadVramUnlocked`/`WriteVramUnlocked`, los lectores, el *swizzle*, el
      muestreo, la CLUT, la mezcla y `WritePixel` no cambian. Se elimina la segunda llamada indirecta de
      `std::function` en cada acceso.
    - La cabecera solo la incluyen `gs_cpu_backend.cpp`, `gs_frontend.cpp` y `tools/gs_replay`; ninguna unidad de
      `recomp/generated`.
    - Validación: suite de 481 tests con los mismos 24 fallos; las 11 de ZTE superadas; GS Replay de `cap2` con los
      1 681 hashes intermedios, los 2 `Present` y la VRAM final idénticos a los 32 parches; `--force-zte` sigue dando
      `IDENTICAL`.
    - Coste: unos −31 ms (−13 %) del tiempo del rasterizador por reproducción de `cap2` (2 VSync), medido en el banco
      de GS Replay; no es tiempo del juego.
      Documentación: `analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md`, secciones 16 a 18.
34. `GS4_prot3w_lwu_r5900_semantics.patch` (convención B). Semántica del generador, cambio general:
    - `ps2xRecomp/src/lib/mmi_translation_helpers.cpp` y `ps2xRuntime/include/ps2_runtime_macros.h`: `PROT3W` rotaba
      las cuatro palabras (`_MM_SHUFFLE(0,3,2,1)`); el R5900 rota las tres inferiores y conserva la palabra 3
      (`{w1, w2, w0, w3}`, `_MM_SHUFFLE(3,0,2,1)`, como PCSX2). La macro no tiene usos en el código generado; se corrige
      igualmente.
    - `ps2xRecomp/src/lib/instruction_translator.cpp`: `LWU` se emitía con `SET_GPR_U32` (extensión de signo); ahora
      extiende con ceros los 64 bits bajos y deja intactos los 64 altos, como PCSX2 y con el mismo efecto que el
      arreglo upstream #244.
    - Pruebas nuevas en `ps2xTest` (`code_generator_tests.cpp`, `ps2_runtime_expansion_tests.cpp`): cadena emitida y
      semántica de ambas instrucciones, incluida la secuencia `lwu`/`or`/`prot3w` de `Morph_sub_h`.
    - Efecto en DMC: el búfer facial que monta `Morph_sub_h` dejaba vértices desplazados o NaN (cuñas naranjas de
      GS-4 y huecos en la cara). En el código EE cambian 270 ficheros: 1 224 líneas `LWU` y 7 `PROT3W`.
    - Validación: suite de 483 tests con los mismos 24 fallos y las 2 nuevas superadas; auditoría de flujo de datos de
      las 1 224 `LWU` y arnés diferencial; corridas del castillo sin las cuñas; moteado de 27240 idéntico con y sin el
      parche.
    - Coste: cambia `ps2_runtime_macros.h`, así que recompila todo el código generado (~10 000 objetos).
      Documentación: `analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md`, secciones 24 a 27.
35. `VISUAL_010_gs_triangle_coverage.patch` (convención B). Fidelidad del GS: cobertura semiabierta de triángulos.
    - `ps2xRuntime/src/lib/gs/gs_cpu_backend.cpp`, `DrawTriangle`: la prueba de cobertura era inclusiva y con
      margen (`w ≥ −1e-4`), y los píxeles de una arista compartida por dos triángulos vecinos se dibujaban dos veces.
      Con mezcla aditiva salían puntos claros; en DMC, una fila de puntos en el cielo del castillo.
    - Ahora se usan funciones de arista exactas en `double`, ancladas igual en los dos triángulos, con la regla
      arriba-izquierda: la convención `[ceil, ceil)` del rasterizador SW de PCSX2, adaptada al muestreo en `+0,5`.
      No cambian la posición de muestreo, `XYOFFSET`, la interpolación, la tijera, la mezcla ni ZTE.
    - Tests: suite nueva `PS2GSTriangleCoverage` (6), por el camino de registros. Comprueba que no hay dobles ni
      huecos y que el dueño no depende del orden, con:
      - mallas subpíxel con las dos orientaciones;
      - aristas horizontales, verticales y diagonales sobre centros de píxel;
      - un abanico;
      - triángulos diminutos y degenerados;
      - tijera;
      - una arista compartida con mezcla aditiva.
    - En el corpus bilineal se vuelven a grabar los 24 hashes de triángulos STQ: en cada uno cambian 3 píxeles con el
      centro exactamente sobre una arista derecha o inferior; los 144 sprites no cambian.
    - Suite: 489 tests, los mismos 24 fallos preexistentes.
    - Validación con GS Replay (`cap2`):
      - desaparecen los 11 puntos del cielo;
      - cambian 433 bytes de VRAM y 48 píxeles de la imagen, todos explicados por la regla o por su propagación
        (posprocesado y copias);
      - 0 grietas;
      - el efecto de ZTE no cambia;
      - es determinista.
    - Coste: en torno al +2 % del tiempo del rasterizador en el banco.
    - No corrige el moteado oscuro ni las líneas diagonales de la oficina (sin captura) ni el mar (GS-5).
      Documentación: `analysis/notes/VISUAL_010_GS_TRIANGLE_COVERAGE.md`.
36. `PERF_004D_gs_async_backend.patch` (convención A — companion `PERF_004D_gs_async_backend.md`). Rendimiento,
    opcional y **desactivado por defecto**: backend GS asíncrono. El nombre conserva la fase en que empezó la
    implementación (PERF_004D); la revisión publicada es la de PERF_004F.
    - `ps2xRuntime/include/runtime/gs/gs_async_backend.h` (nuevo, solo cabecera; ninguna cabecera del runtime la
      incluye, así que el EE generado no se recompila). Encola las operaciones del GS en una cola SPSC de 8192
      ranuras, con copia profunda y MXCSR por operación, y las ejecuta en un hilo consumidor sobre `GSCpuBackend`.
      - Barreras en las lecturas de VRAM y de transferencias.
      - Presentación por marca pedida por el presentador.
      - *Fail-stop* (código 70) ante una excepción o un bloqueo del consumidor.
      - Liberación de los búferes de subida tras usarlos.
      - **Presupuesto de bytes de subida pendientes** (por defecto 32 MiB). Una subida individual mayor que el
        presupuesto se admite sola, cuando no hay nada pendiente.
    - `ps2xRuntime/src/lib/checkpoint/checkpoint_sections.cpp`: `GS::checkpointIdle()` antes de leer o escribir la
      VRAM en checkpoints. No hace nada con el backend síncrono.
    - Lado DMC, `runtime/dmc_overrides.cpp`: instala el backend solo con `DMC_GS_ASYNC=1`. Variables opcionales:
      - `DMC_GS_ASYNC_PENDING_BUDGET=<bytes>` (`18446744073709551615` = sin límite);
      - `DMC_GS_ASYNC_CAPACITY`;
      - `DMC_GS_ASYNC_UPLOAD_RETAIN`, `DMC_GS_ASYNC_UPLOAD_BUDGET`;
      - `DMC_GS_ASYNC_AFFINITY=physical`;
      - `DMC_GS_ASYNC_FINISH_BARRIER=1`.
    - Validación:
      - 85/85 tests de concurrencia, integración, memoria y presupuesto;
      - GS Replay `cap2` idéntico al síncrono byte a byte, también con ZTE forzado;
      - checkpoints síncrono y asíncrono idénticos en las 12 secciones;
      - cierre ordenado.
    - Medido en PERF_004E con carga comparable: ×1,64 en la oficina y ×1,77 en el castillo.
    - Pendiente: combate, pausa y gameplay con mando en asíncrono; comparación de imágenes en PERF_004F.
      Documentación: `PERF_004D_gs_async_backend.md` (este directorio) y
      `analysis/notes/PERF_004F_GS_QUEUE_BYTE_BUDGET.md`.
37. `AUDIO_002_1_mixer_clock.patch` (convención A — companion `AUDIO_002_1_mixer_clock.md`). Audio, **experimental y
    activo por defecto**: mezclador con reloj de guest y salida WAV determinista. Solo cambia la salida; las
    respuestas de TSNDDRVM que ve el juego no cambian.
    - `ps2xIOP/include/ps2x/iop/audio_dsp.h` (nuevo, solo cabecera): SPU-ADPCM (movido sin cambios desde
      TSNDDRVM), remuestreador Catmull-Rom en enteros, lector de clips XAG e interfaz `AudioRenderSource`.
    - `ps2xRuntime/src/lib/audio/audio_mixer.h` (nuevo, privado): anillo SPSC acotado (el productor nunca toca el
      índice de lectura), `DeviceGate` entre callback y cierre, `WavSink` y `AudioMixer` (960 frames por tick:
      48 000 / `PS2X_AUDIO_FIELD_HZ`, 50 por defecto).
    - `ps2_iop_host.{h,cpp}`: un `AudioStream` de 48 kHz s16 estéreo; `iop_host.h`: API opcional con
      implementación vacía.
    - `ee_scheduler.h`/`EeScheduler.cpp`: observador de VBlank (no cambia ciclos, orden de eventos ni los 60 Hz);
      `ps2_runtime.cpp` lo registra.
    - `tsnddrvm_xag.cpp`: el XAG entra como fuente de guest (WAV); en modo `free` (defecto) un worker reproduce
      una copia independiente en tiempo real por un flujo acotado (~0,5 s), en lugar del `std::deque` sin límite.
    - `ps2xTest`: 18 tests.
    - Ninguna cabecera incluida por el EE generado cambia: no se regenera ni se recompila `generated`.
    - Variables: `PS2X_AUDIO_MIXER=0` (ruta anterior), `PS2X_AUDIO_XAG_MODE=guest|free|off`,
      `PS2X_AUDIO_DEVICE=0`, `PS2X_AUDIO_WAV=<ruta>`, `PS2X_AUDIO_WAV_TICKS=a:b`, `PS2X_AUDIO_FIELD_HZ`,
      `PS2X_AUDIO_STATS_TICKS`.
    - Validación:
      - 18/18 tests del mezclador (×5) y 85/85 del GS asíncrono; GS Replay sin cambios;
      - WAV del castillo idéntico en 5 configuraciones y bit a bit frente a un decodificador independiente;
      - checkpoints idénticos en las 12 secciones; restauración a mitad de clip sin audio antiguo;
      - mismas líneas `[TSNDDRVM]` que la referencia, también con `PS2X_AUDIO_MIXER=0`;
      - rendimiento dentro de ±2,5 % de la referencia con carga comparable.
    - Limitaciones: el exe sale con `std::_Exit(0)` (sin destructores al cerrar), así que la cabecera del WAV puede
      quedar hasta 1 s por detrás de los datos; no se midió PCSX2 en vivo; no implementa PSS, SE, BGM ni SPU2.
      Documentación: `AUDIO_002_1_mixer_clock.md` (este directorio) y
      `analysis/notes/AUDIO_002_1_2_MIXER_CLOCK.md`.
38. `AUDIO_002_3_xag_volume.patch` (convención A — companion `AUDIO_002_3_xag_volume.md`). Audio: volumen,
    volumen maestro y fundidos de las voces XAG, reconstruidos del IRX `TSNDDRVM.IRX`.
    - `ps2xIOP/include/ps2x/iop/audio_dsp.h`:
      - registro del canal y funciones del IRX: `XagSetVol` (0x38), `XagSetFade` (0x36), `XagSetFadeout` (0x37),
        `XagSetMVol` (0x72), `xag_default` (0x70) y `xag_atick`;
      - nivel `((vol × entry) >> 14) × MVol >> 14`, ley de paneo de seno, VOLL/VOLR de 15 bits;
      - `XagVoiceControl` (dos colas acotadas de 64 comandos) y `XagGainRenderer` (`x × VOL >> 14`, rampa de
        200 frames).
    - `ps2xIOP/src/modules/tsnddrvm_xag.cpp`:
      - comandos nuevos y volúmenes de `XagStandby`/`XagStandby2` y `TsndInitXag`;
      - aticks a 240 Hz de tiempo emulado (200 frames a 48 kHz, fase de 100 frames);
      - un fundido de salida que llega a 0 deja el canal en el estado 0 (`xag_stop`, visible en `XagChkPlay`);
      - la fuente de guest y el flujo `free` aplican el mismo modelo;
      - payload v2 compatible, con `XagMVol` = 0x3FFF al cargar un driver inicializado.
    - `ps2xIOP/src/{module_factories.h,builtin_profiles.cpp}`: tablas de paneo de las entradas y `xag_pan_tbl`.
    - `ps2xTest`: `audio_xag_volume_tests.cpp`, 11 tests.
    - No cambia `ps2xRuntime` ni ninguna cabecera incluida por el EE generado (no se recompila `generated`).
    - Validación:
      - 29/29 tests de audio y 85/85 de GS;
      - WAV del castillo con fundido idéntico a una referencia independiente del modelo IRX;
      - WAV idéntico con GS síncrono y asíncrono;
      - lógica igual en la ruta anterior;
      - rendimiento +0,4 % en la oficina.
    - Limitaciones:
      - 240 Hz inferido y fase sin medir;
      - rampa anti-clic distinta del hardware;
      - ganancia por defecto −2 LSB frente al parche 37;
      - la ruta anterior no aplica ganancia;
      - opcodes por canal, pausa y pitch no modelados.
      Documentación: `AUDIO_002_3_xag_volume.md` (este directorio) y
      `analysis/notes/AUDIO_002_3_XAG_VOLUME.md`.

39. `AUDIO_002_4_xag_checkpoint_v4.patch` (convención A — companion `AUDIO_002_4_xag_checkpoint_v4.md`). Audio:
    restauración de las voces XAG desde checkpoints (payload TSNDDRVM v4).
    - `ps2xIOP/include/ps2x/iop/audio_dsp.h`:
      - hash FNV-1a del estado del decodificador ADPCM y del remuestreador;
      - la fuente viva publica su posición y su hash;
      - `XagGainRenderer::resumeStopping`, para reanudar dentro de la rampa final.
    - `ps2xIOP/src/modules/tsnddrvm_xag.cpp`:
      - payload v4 = cuerpo v2 + `XagMVol` + por canal: rango del clip, estado de volumen completo, tipo de voz
        (sonando o rampa final), posición, identidad del clip y hash;
      - carga de v2, v3 y v4. La voz se relanza en el primer RPC tras la carga, reproduciendo de forma determinista
        el decodificador y el remuestreador hasta la posición y comprobando el hash; ante una discrepancia, silencio y
        log;
      - v2 se reconstruye desde `playStartTick`, la entrada y el skip;
      - la parada por fundido solo cancela la copia `free`, y la fuente de guest termina su rampa de 200 frames;
      - el worker `free` reintenta el primer bloque durante un máximo de 2 s si el dispositivo aún no está abierto.
    - `ps2xTest`: `audio_xag_checkpoint_tests.cpp`, 2 tests.
    - No cambia `ps2xRuntime` ni ninguna cabecera incluida por el EE generado (no se recompila `generated`). No
      cambian las versiones de sección del checkpoint.
    - Validación (exe construido desde `a46af4f5`):
      - restauraciones v4, v3 y v2 y durante un fundido con WAV idéntico a la ejecución continua (o a un
        decodificador independiente en el v2 de la oficina);
      - prueba aislada del final de la voz y de la cola del fundido: todo idéntico;
      - 31/31 tests de audio;
      - rendimiento igual al del parche 38.
    - Compatibilidad: los exes con este parche cargan v2, v3 y v4; los de 37 y 38 parches rechazan v4 con un error
      explícito.
    - Limitaciones:
      - final de voz probado solo de forma aislada (el GS rechaza el guardado en esa zona del juego);
      - coste de relanzamiento lineal con la posición (122,7 ms cerca del final de la voz más larga, ISO en caché);
      - la cancelación de un worker `free` activo no se ha ejercitado en el juego.
      Documentación: `AUDIO_002_4_xag_checkpoint_v4.md` (este directorio) y
      `analysis/notes/AUDIO_002_4_XAG_CHECKPOINTS.md`.

40. `AUDIO_002_5_pss_adma.patch` (convención A — companion `AUDIO_002_5_pss_adma.md`). Audio: PCM de las
    películas PSS por ADMA. **Experimental y opt-in.** Contenido = revisión r2 del candidato (no c3).
    - Activación: `PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000` y `PS2X_SD_ADMA=1`. Hacen falta las dos; con
      `PS2X_SD_ADMA=1` sin alias válido, ADMA se ignora con un aviso. Sin variables, igual que con 39 parches.
    - `ps2xRuntime/src/lib/Kernel/Stubs/SIF.cpp`: alias de 24 bits del principio del heap SIF; almacén, claves y
      checkpoint canónicos; parser estricto (rechaza base 0, desalineación y caracteres sobrantes).
    - `ps2xRuntime/src/lib/audio/pss_audio.h` (nuevo, privado del runtime): reloj ADMA (960 frames por field PAL, un
      bloque de 1024 bytes cada 256 frames), fuente `Pss` del mezclador con BVOL con signo, `sdAdmaEnabled()`.
    - `ps2xRuntime/src/lib/Kernel/Stubs/Audio.cpp`: `BlockTrans` por tiempo del guest, fuente `Pss`, `SD_P_BVOLL/R`,
      aviso si el búfer no es una dirección de 24 bits, instantánea `sdAdmaDebugState`.
    - `ps2xRuntime/src/lib/Kernel/Stubs/MPEG.cpp`: retención del PES de audio hasta que el callback lo acepta.
    - `ps2xRuntime/src/lib/ps2_iop_host.cpp`: puente con el mezclador del host.
    - `ps2xTest`: `audio_pss_tests.cpp` (11 tests) y `pss_sif_libsd_tests.cpp` (20 tests); 551 en total.
    - No cambia ninguna cabecera incluida por el EE generado (no se recompila `generated`) ni el formato de
      checkpoint.
    - Validación (exe `d497a9a0`, construido desde `d21ad507`):
      - PCM idéntico a una referencia extraída de la ISO en los tramos comparados; WAV determinista;
      - sin variables, solo alias y solo ADMA: WAV idéntico al exe de 39 parches;
      - suite completa: sin variables y con solo ADMA, mismos veredictos que con 39 parches.
    - Fallos conocidos de upstream con el modo experimental: 21 tests de SIF con el alias de DMC (20 usan la ventana
      como memoria del EE; 1 exige el heap IOP fuera de la RDRAM) y 2 de `sceSdRemote` con ADMA (cursor antiguo).
      La suite estándar de upstream se ejecuta sin el alias.
    - Limitaciones:
      - salida audible con saltos por la cadencia de 60 Hz frente al contenido PAL;
      - ganancia SPU2 sin contraste con hardware;
      - cola de ~0,25 s perdida al terminar; la segunda película arranca 2 ticks más tarde;
      - cinemáticas dentro del juego sin probar;
      - el alias se solapa numéricamente con la RDRAM del EE; un checkpoint guardado con él necesita la misma
        configuración al cargar. Alternativa futura: espacio de memoria IOP propio.
      Documentación: `AUDIO_002_5_pss_adma.md` (este directorio) y `analysis/notes/AUDIO_002_5_PSS_ADMA.md`.

41. `SCHED_DEBT_host_lag_bound.patch` (convención A — companion `SCHED_DEBT_host_lag_bound.md`). Planificador: límite
    opcional de la deuda de reloj de pared de la cadena de VBlanks. **Experimental y opt-in.**
    - Activación: `PS2X_SCHED_MAX_HOST_LAG_MS=L` (0–10 000). Sin la variable, deuda ilimitada: igual que con 40
      parches. Valor recomendado para las pruebas actuales de DMC: 50; 100 como alternativa documentada.
    - `ps2xRuntime/src/lib/Kernel/sched_host_debt.h` (nuevo, privado del runtime): `maxHostLag()` y
      `boundHostDebt(anterior, ahora) = max(anterior, ahora − L)`.
    - `ps2xRuntime/src/lib/Kernel/EeScheduler.cpp`: solo el plazo de pared del siguiente VBlankStart se rebasa; el
      plazo en ciclos EE, el VBlankEnd, el número y el orden de los VBlanks no cambian.
    - `ps2xTest`: `sched_host_debt_tests.cpp` (4 tests); 555 en total.
    - No cambia ninguna cabecera incluida por el EE generado (build incremental: 1 objeto) ni el formato de
      checkpoint.
    - Validación (exe `32b6e9a2`, construido desde `d21ad507`):
      - sin variable y con L50: WAV idénticos a 40 parches en demo PSS, oficina, fundido, castillo y v4;
      - la ráfaga de unos 180 fields/s tras el fundido de la oficina desaparece con L50;
      - suite completa: 547/555, los mismos 8 fallos que con 40 parches.
    - Limitaciones:
      - **no corrige los 60 Hz del contenido PAL**: la demo PSS sigue recortando un 16,7 % en reproducción estable
        (corrección PAL por separado);
      - L50 medido en una sola máquina;
      - las paradas del host ya no se recuperan acelerando el tiempo perdido.
      Documentación: `SCHED_DEBT_host_lag_bound.md` (este directorio) y `analysis/notes/SCHED_DEBT_HOST_LAG.md`.

42. `SCHED_PAL_004_video_profile_sched_v2.patch` (convención A — companion
    `SCHED_PAL_004_video_profile_sched_v2.md`). Planificador: perfil de vídeo PAL opcional (VBlank de 50 Hz cuando el
    guest declara un modo PAL) y sección SCHED v2 de checkpoint que guarda el modo declarado. **Experimental y
    opt-in.**
    - Activación:
      - `PS2X_SCHED_VIDEO_PROFILE=auto`: periodo PAL (20 000 µs = 5 898 240 ciclos EE) cuando el guest declara PAL
        (`SetGsCrt` / `sceGsResetGraph`); NTSC y modo desconocido conservan el periodo histórico (16 667 µs =
        4 915 299 ciclos);
      - `PS2X_SCHED_VBLANK_HZ=N` (24–120): forzado explícito, con prioridad sobre `auto`; sirve para checkpoints
        antiguos sin modo declarado;
      - sin variables: periodo histórico, igual que con 41 parches.
    - Independiente del parche 41: el perfil PAL no activa `PS2X_SCHED_MAX_HOST_LAG_MS`. Para las pruebas de audio
      PSS de DMC: `auto` + `PS2X_SCHED_MAX_HOST_LAG_MS=50` + `PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000` +
      `PS2X_SD_ADMA=1`.
    - `ps2xRuntime/src/lib/Kernel/sched_vblank_profile.h` (nuevo, privado del runtime) y `EeScheduler.cpp`: el
      periodo se lee solo al programar el siguiente VBlankStart (y en el arranque en frío). Una sola llamada
      `scheduleEvent(deadlineCycle + periodo, max(anterior, ahora − L) + periodo de pared, VBlankStart)`: el ciclo lo
      fija el perfil y la base de pared el parche 41.
    - `Stubs/GS.cpp`, `Syscalls/System.cpp`: notificación del modo declarado.
    - Checkpoints: el formato global `.dmck` sigue en versión 2; SCHED pasa a v2 (cuerpo v1 + `u8 mode, u8 crtMode,
      u8 interlace, u8 reserved`). Identidad nueva `5243f27f2dc5a8a93bf496298dfb9193904e0b7c9bc832a5bd830613e75d4fdc`;
      la antigua (`c3db86c0…`) solo se acepta con el contrato SCHED v1 exacto, y el modo se restaura como
      desconocido. Los ejecutables anteriores a este parche rechazan los checkpoints SCHED v2.
    - `ps2xTest`: `sched_vblank_tests.cpp` (5) y `sched_checkpoint_tests.cpp` (12); 572 en total.
    - No cambia ninguna cabecera incluida por el EE generado (24 objetos del runtime, 0 de `generated`).
    - Validación (exe `3feb2074`, construido desde `20515114`):
      - suite 564/572, los mismos 8 fallos que con 41 parches; selftest de checkpoint 97/0;
      - demo PSS `0x234` desde un checkpoint SCHED v2 con `auto` + L50: PCM idéntico a la referencia de la ISO, 0
        recortes y 0 subdesbordamientos en la corrida validada (17,7 % recortado a 60 Hz);
      - WAV XAG y PSS iguales a sus referencias; checkpoints SCHED v1 compatibles.
    - Limitaciones: experimental; L50 medido en una máquina; VBlank de 500 µs, PAL no entrelazado, `CSR.FIELD` y
      `SetTargetFPS(60)` sin cambios; respuesta visible al mando no verificada; las paradas del dispositivo de audio
      del host siguen pudiendo recortar.
      Documentación: `SCHED_PAL_004_video_profile_sched_v2.md` (este directorio) y
      `analysis/notes/SCHED_PAL_VIDEO_PROFILE.md`.

43. `PERF_014A_gif_arbiter_packet_info.patch` (convención A — companion `PERF_014A_gif_arbiter_packet_info.md`). Árbitro
    GIF: identidad (PATH, DIRECTHL, IMAGE) del paquete que `GifArbiter::drain()` está entregando, consultable desde el
    callback. Sustituye al espejo del layout privado de `GifArbiter` que usaba el backend GPU experimental.
    - `ps2xRuntime/include/runtime/gs/ps2_gif_arbiter_packet.h` (nuevo): `GifArbiterPacketInfo` y
      `gifArbiterCurrentPacket()`. Lo incluye solo quien lo necesita; `ps2_gif_arbiter.h` (incluido por todo el EE
      generado) no cambia.
    - `ps2xRuntime/src/lib/gs/ps2_gif_arbiter.cpp`: contexto `thread_local` publicado con un ámbito RAII alrededor de
      cada callback de `drain()` (copia previa del PATH y los flags, restauración en drains anidados y excepciones).
      El orden de arbitraje, los argumentos del callback y el GS software no cambian.
    - `ps2xTest`: `gif_arbiter_packet_tests.cpp` (9 tests); 581 en total.
    - No cambia ninguna cabecera incluida por el EE generado: build incremental de 1 objeto del runtime
      (`ps2_gif_arbiter.cpp`) más la librería y el enlace.
    - Validación:
      - `patched_commit` reproducido por `apply_patchset()` desde un clon nuevo;
      - suite 573/581, las mismas 8 fallas que con 42 parches;
      - 7 mutaciones del árbitro detectadas;
      - tráfico GIF, imágenes y ruta software comparados en `analysis/local/PERF_014A_GIF_ARBITER_PATCH43.md`.
    - Limitaciones: la identidad solo es válida durante el callback síncrono y en el mismo hilo.
      Documentación: `PERF_014A_gif_arbiter_packet_info.md` (este directorio).

44. `CDMODULE_001_plain_copy_modes_fno7_alias.patch` (convención A — companion
    `CDMODULE_001_plain_copy_modes_fno7_alias.md`). CDMODULE: lecturas simples con la semántica de
    `CdReadProc@0x7E0` del IRX.
    - `mode` sin `&2` ni `&8` (0, 1, 5) es la misma copia al EE.
    - `fno=7` (`CdItemRead`) es alias de `fno=2` (tabla `0x2798`, entrada `0x18B4`).
    - `EE_TransSize` vale 0 al empezar cada lectura bien formada (`0x838`), así que `fno=8` nunca devuelve el tamaño
      de la lectura anterior.
    - Dos campos genéricos en `CdModuleBindings` (`plainCopySelectBits`, `readAliasFunction`), con valor 0 por
      defecto; solo el perfil de DMC los activa (`0x0A`, `7`). Los logs indican el `fno` real.
    - `ps2xTest`: 15 tests en `ps2_iop_tests.cpp` (suite `DMC CDMODULE CdReadProc semantics (patch 44)`).
    - Validación:
      - el original (PCSX2) confirma destinos, tamaños, `mode=5` y `fno=8`;
      - `patched_commit` reproducido por `apply_patchset()`;
      - suite sin regresiones;
      - en el juego, en una compilación de pruebas con el parche 43 (GS por GPU y por CPU).
    - Limitaciones: `&8` sin `&2` sigue sin soporte; el `recv` de las RPC `NOWAIT` es síncrono (comportamiento del
      runtime); el defecto visual de los menús es posterior a la carga (VISUAL_011).
      Documentación: `CDMODULE_001_plain_copy_modes_fno7_alias.md` (este directorio) y
      `analysis/notes/CDMODULE_001_ITEM_RESOURCE_LOADING.md`.

45. `VISUAL_011_gs_image_block_addresses.patch` (convención A — companion
    `VISUAL_011_gs_image_block_addresses.md`). HLE de libgraph: `sceGsExecLoadImage`/`sceGsExecStoreImage` usan la
    dirección de bloque que reciben (unidades de 64 palabras, las de `BITBLTBUF.DBP/SBP`) sin multiplicarla por 8.
    - `sceGsSetDefLoadImage@0x100CC0` y `sceGsSetDefStoreImage@0x100EA8` del ELF guardan `dbp`/`sbp` sin escalar en
      `BITBLTBUF`; el ×8 llevaba cada subida a `(8·dbp) & 0x3FFF` mientras el juego dibujaba con `TEX0.CBP = dbp`.
    - Backport mínimo (2 líneas) de upstream `ccc1655f` (PR #359); no incorpora su cambio de formato de `GsImageMem`
      (la estructura Store de esta libgraph mide 0x70 bytes y no coincide con la que supone upstream). Retirar al
      actualizar a un upstream que contenga `ccc1655f`.
    - `ps2xTest`: 6 tests `patch 45:` en `ps2_gs_tests.cpp` (dirección absoluta en VRAM con el swizzle de referencia,
      StoreImage desde datos escritos directamente en VRAM); fallan sobre el vendor anterior.
    - Validación:
      - `patched_commit` `3438c02e` reproducido por `apply_patchset()`;
      - suite con las mismas fallas por nombre que la referencia del 44;
      - en el juego, en una compilación de pruebas con el parche 43 (GS por GPU y por CPU):
        inventario (estrella, amuleto, nombres, iconos, marcos), logo CAPCOM y pantalla de carga de la
        tarjeta de memoria corregidos; oficina idéntica; PSS y CDMODULE sin cambios.
    - Limitaciones: `Vram_clr` pasa a borrar los 4 MB (antes 512 KB), sin observación separada; `Color_edit_disp`
      (StoreImage, depuración) no ejecutado.
      Documentación: `VISUAL_011_gs_image_block_addresses.md` (este directorio) y
      `analysis/notes/VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md`.

46. `VISUAL_012A_vu0_scalevector_f12_scale.patch` (convención A — companion
    `VISUAL_012A_vu0_scalevector_f12_scale.md`). HLE de libvu0: `sceVu0ScaleVector` toma la escala solo de `f12`.
    - `sceVu0ScaleVector@0x102D80` del ELF es `lqc2 vf4,0(a1); mfc1 t0,f12; qmtc2.ni t0,vf5; vmulx.xyzw vf6,vf4,vf5x;
      jr ra; sqc2 vf6,0(a0)`: `a2` no es un argumento. El stub usaba `a2` (como float y luego como entero) cuando
      `f12 == ±0`; en `Set_light_matrix`/`Eff_md_set_light_matrix`, `f12 = Get_light_str = 0` fuera del radio de una
      luz y `a2` contiene el color de otra luz, así que esas luces aportaban ×40–×58 en vez de 0 (sobreiluminación).
    - Backport del bloque de `sceVu0ScaleVector` de upstream `ccc1655f` (PR #359), sin el resto de `VU.cpp`. Retirar al
      actualizar a un upstream que contenga `ccc1655f`.
    - `ps2xTest`: 5 tests `ScaleVector_*` en `ps2_vu_tests.cpp` (4 discriminantes que fallan sobre el vendor anterior y 1
      de cobertura de `w`, signos, escalas pequeñas y operandos con alias).
    - Validación:
      - `patched_commit` `c0fe8e9e` reproducido por `apply_patchset()`;
      - suite con las mismas fallas por nombre que la referencia del 45;
      - en el juego, en una compilación de pruebas con GS por GPU y el 43; comparación con PCSX2:
         caras, pelo, espada y Trish iguales al original, A ×2–×17;
      - exe definitivo idéntico píxel a píxel al diagnóstico B (oficina 331/331, castillo
        248/248); CPU estable; menús e inventario iguales.
    - Limitaciones: multiplicación con `float` del host (no FMAC de la VU0); el fuego y los efectos aditivos
      (VISUAL_013) divergen igual con y sin el parche.
      Documentación: `VISUAL_012A_vu0_scalevector_f12_scale.md` (este directorio) y
      `analysis/notes/VISUAL_012A_VU0_SCALEVECTOR_LIGHTING.md`.

47. `VISUAL_012B_vu0_r_register_per_vu0.patch` (convención A — companion
    `VISUAL_012B_vu0_r_register_per_vu0.md`). Recompilador y runtime: registro R de la VU0 con la semántica real y un
    único R por VU0.
    - `VRNEXT` avanzaba un xorshift inventado y no escribía `ft`; `VRINIT` lo sembraba con un LCG; R vivía en
      `R5900Context::vu0_r` (uno por contexto EE). En DMC, `vrnext.x vf5,R` dejaba `vf5.x` sin tocar y `Rand_set*`
      devolvía basura: faltaban fuego, humo, chispas y polvo.
    - Ahora: LFSR de 23 bits (x^23 + x^5 + 1, `R = 0x3F800000 | 23 bits`); `VRNEXT` avanza también con `ft = vf0` o
      máscara vacía y escribe los campos `dest`; `VRGET`, `VRINIT`, `VRXOR`, `CTC2 R` y `CFC2 R` (valor completo) sobre
      `runtime->vu0().state().r`, el R de la VU0 de cada runtime, compartido por los hilos EE, usado por el modo micro
      y guardado en la sección CORE. Emitido en línea: ninguna cabecera del código generado cambia.
    - Semántica de la PR #469 de upstream (abierta) y de la medición en consola del issue #439; donde PCSX2 2.8.2
      difiere de la consola (intérprete con `ft = vf0`, `CFC2` a 23 bits) se sigue la consola.
    - Checkpoints: mismo formato; al cargar, un R en el punto fijo (estado 0) se avisa y no se sustituye.
    - Código generado: cambian solo `Seed_set`, `Rand_set1_1`, `Rand_set0_1`, `Rand_set_sp1_1` y `Rand_set_sp0_1`.
      **Exige** recompilar `ps2_recomp` (`pipeline.py tools`) y regenerar; ver la ficha.
    - `ps2xTest`: 12 tests nuevos en `ps2_runtime_expansion_tests.cpp`, 1 sustituido en `code_generator_tests.cpp`, 1
      adaptado; 4 discriminantes fallan sobre el vendor anterior.
    - Validación: `patched_commit` `35ecedab` reproducido por `apply_patchset()`; suite con las mismas fallas por
      nombre que la referencia del 46; en el juego, en una compilación de pruebas con GS por GPU y el 43.
    - Cierra parcialmente VISUAL_013: explosión de la moto, fuego detrás de Trish, haz y tinte naranjas, humo y polvo de
      la puerta del castillo coinciden con PCSX2 en las escenas probadas.
      Documentación: `VISUAL_012B_vu0_r_register_per_vu0.md` (este directorio) y
      `analysis/notes/VISUAL_012B_VU0_R_REGISTER.md`.

48. `MASTER_002_vu1_snapshot_copy.patch`. **Solo en la rama experimental `experiment/xm2`.** Copia SSE2 de la instantánea de 16 KiB de la memoria VU1 en el despachador nativo.
    - `std::memcpy` usa `rep movsb` con ese tamaño. En el Ryzen 7 7735HS usado, esa instrucción es unas 20 veces más lenta cuando `(destino − origen) mod 4096 = 0x10`, y la posición de los dos bloques cambia en cada arranque.
    - Medido provocando la posición mala: 55,0 fields/s frente a 79,8 con una posición normal; con el parche, 83,2 y 84,7 (escena de fuego, sin límite de velocidad). No acelera los arranques normales.
    - Que los arranques lentos vistos sin provocarlos (unos 2 de 160) se debieran a esto es una inferencia: sus direcciones no se registraron.
    - Validación de conjunto y límites: `analysis/notes/MASTER_002_XM2.md`.

49. `MASTER_002_vu1_dispatch_regions.patch`. **Solo en la rama experimental `experiment/xm2`.** El despachador VU1 identifica por separado la parte común de la micromemoria (0x0000–0x397F) y el módulo cargado en 0x3980.
    - El juego sube diez bloques comunes y cambia uno de diez módulos en 0x3980. Con un único hash de los 16 KiB, cada módulo nuevo dejaba sin programas compilados también a la parte común: en el interior de la Misión 1 todo pasaba al intérprete (1,5 fields/s).
    - Ningún programa cruza 0x3980 ni sale de su módulo; el generador lo comprueba. Los restos de un módulo anterior más largo no influyen.
    - Si una parte no se reconoce, se usa el hash completo, como antes, y en último término el intérprete.
    - **Limitación:** la tabla (solo hashes y tamaños) es específica de SLES_503.58 y está dentro del parche de vendor. Se conserva así porque es el código exacto que se validó; debe pasar al código generado antes de proponerlo para `master`.
    - Validación de conjunto y límites: `analysis/notes/MASTER_002_XM2.md`.

50. `MASTER_002_dma_chain_segments.patch`. **Solo en la rama experimental `experiment/xm2`.** Cadenas DMA de origen (VIF0, VIF1 y GIF) en dos pasos: primero se leen las etiquetas y después se copia una sola vez.
    - Una cadena que termina no puede haber repetido estado, así que sobra el conjunto de estados visitados. Si se agota el presupuesto, hay un error, una etiqueta en KSEG2/3 o más de 32 MiB, no se cambia nada y decide el recorrido original.
    - Los búferes de cada canal se reutilizan; no son visibles para el juego ni para los puntos de control.
    - Validación de conjunto y límites: `analysis/notes/MASTER_002_XM2.md`.

51. `MASTER_002_vif1_unpack_fast_path.patch`. **Solo en la rama experimental `experiment/xm2`.** Camino rápido SSE4.1 de `UNPACK` para V2-16, V3-32, V4-32, V4-8 y V4-5.
    - Con y sin signo, modos 0, 1 y 3, con TOPS y vuelta en 0x3FF. Máscara, modo 2, `CL < WL`, bloques con huecos, otros formatos y datos truncados siguen por el bucle original.
    - V2 y V3 conservan Z/W como el bucle original; no se afirma que el hardware haga lo mismo.
    - Parches 50 y 51 juntos: resultado idéntico al original en 520.000 casos al azar, 290.304 `UNPACK` sistemáticos, 103 casos límite y 13 listas reales; −7,4 a −11,6 ms por field en cinco escenas pesadas.
    - Validación de conjunto y límites: `analysis/notes/MASTER_002_XM2.md`.

52. `MASTER_002_window_fps_option.patch`. **Solo en la rama experimental `experiment/xm2`.** `PS2X_WINDOW_FPS` fija la frecuencia de refresco de la ventana (60 por defecto, como antes; 0 = sin límite).
    - Solo afecta a la ventana, nunca al reloj emulado. Con 50 fields/s y la ventana a 60, cerca del 16 % de las imágenes duraban más de 30 ms; a 240, casi ninguna. No mide el monitor.
    - Validación de conjunto y límites: `analysis/notes/MASTER_002_XM2.md`.
