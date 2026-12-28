# Índice histórico de investigación — dmc-recomp

Orden cronológico. [GAMEPLAY_CURRENT_STATUS.md](GAMEPLAY_CURRENT_STATUS.md) es una referencia histórica (estado al
2026-10-29). Estado reciente de la investigación de rendimiento y del GS: [PERF_004_PROGRESS.md](PERF_004_PROGRESS.md).
Las fechas proceden de las propias notas o, en su defecto, del historial de Git.
«Local» significa que el código o resultado existe en el árbol de trabajo del mantenedor, pero no está
versionado.

## 1. Infraestructura y límites de función (2026-09-07 – 09-09)

| ID | Problema | Descubrimiento principal | Estado | Documento |
|---|---|---|---|---|
| Scaffold | estructura, lock de upstream, pipeline | baseline `14b1e5c`; Game Overrides ligados a ELF/entry/CRC | cerrado | [../UPSTREAM.md](../UPSTREAM.md) |
| HUGE_GENERATED_FILES | archivos generados gigantes que no compilan | límites Ghidra R6 erróneos en funciones VU0 → triage con `ret0` (origen de los 20 `ret0`) | histórico; afirmación «0 llamadores JAL» **RETRACTADA** en [GAMEPLAY_001_RET0_AUDIT.md](GAMEPLAY_001_RET0_AUDIT.md) | [HUGE_GENERATED_FILES.md](HUGE_GENERATED_FILES.md) |
| BLOCKER_001 | bucle en `0x100088` | hueco `DI/EI` sin función en el CSV de Ghidra | **RESUELTO** | [BLOCKER_001_entry_di_gap.md](BLOCKER_001_entry_di_gap.md) |
| SYMTAB_BASELINE | ¿qué fuente de límites usar? | `.symtab` del ELF: 0 solapes, 0 funciones gigantes; pasa a ser el baseline | **adoptado** | [SYMTAB_BASELINE_PROMOTION.md](SYMTAB_BASELINE_PROMOTION.md) |
| OBJECT_TABLE | tablas de trabajo en `0x0110E720` | hipótesis de estructura de objetos | hipótesis no confirmada | [OBJECT_TABLE_0x0110e720.md](OBJECT_TABLE_0x0110e720.md) |

## 2. IOP / CD / película (2026-09-08 – 09-23)

| ID | Problema | Descubrimiento principal | Estado | Documento |
|---|---|---|---|---|
| BLOCKER_002 | salto indirecto a `0x2000100` en `Print_message` | servicio CD-read `sid=0x12345678` sin HLE → corrupción de memoria; `CdModuleService` mínimo (`fno=2 mode=1`) | **RESUELTO** (auditado) | [BLOCKER_002_indirect_jump_top_of_ram.md](BLOCKER_002_indirect_jump_top_of_ram.md), [BLOCKER_002_CHECKPOINT_FASE_E.md](BLOCKER_002_CHECKPOINT_FASE_E.md), [BLOCKER_002_ASTRA_AUDIT.md](BLOCKER_002_ASTRA_AUDIT.md) |
| BLOCKER_003 | película PSS sin transporte CD | RPC `fno=9/0xA/0xC/0xD` de streaming implementados | **RESUELTO** (solo transporte) | [BLOCKER_003_cdmodule_movie_streaming.md](BLOCKER_003_cdmodule_movie_streaming.md) |
| BLOCKER_004 | datos PSS llegan al EE sin vídeo visible | heap/arena, orden de lotes del scheduler, propiedad de `sceMpegInit`, recirculación de `viBuf`, `sceGsSetDefDBuffDc`, presentación FIELD | formalmente **OPEN** en su nota; película estable según el usuario (checkpoint PRE_PERF) | [BLOCKER_004_pss_video_output.md](BLOCKER_004_pss_video_output.md), [BLOCKER_004_PRE_PERF_KNOWN_GOOD_CHECKPOINT.md](BLOCKER_004_PRE_PERF_KNOWN_GOOD_CHECKPOINT.md) |
| ARCH_AUDIT_002 | arquitectura MPEG/render | auditoría cruzada de implementación | referencia | [ARCH_AUDIT_002_SOL_CROSS_IMPLEMENTATION_MPEG_RENDER_ARCHITECTURE.md](ARCH_AUDIT_002_SOL_CROSS_IMPLEMENTATION_MPEG_RENDER_ARCHITECTURE.md) |

Subfases de BLOCKER_004 (ver la nota principal para el orden): auditorías Astra/Fable; P3.6, P3.11–P3.15.2,
P4.0–P4.2.4 y Q6–Q10.1:

- [BLOCKER_004_ASTRA_AUDIT](BLOCKER_004_ASTRA_AUDIT.md)
- [P3.6](BLOCKER_004_P36_HEAP_COLLISION_AUDIT.md)
- [P3.11 Astra](BLOCKER_004_ASTRA_P311_OVERNIGHT.md)
- [P3.11.1](BLOCKER_004_FABLE_P3111_CAUSAL_AUDIT.md)
- [P3.12](BLOCKER_004_P312_SCHEDULER_BATCH_ORDER.md)
- [P3.13](BLOCKER_004_P313_SCEMPEGINIT_OWNERSHIP_MATRIX.md)
- [P3.13.1](BLOCKER_004_P3131_VISUAL_LANGUAGE_TRACE.md)
- [P3.14](BLOCKER_004_P314_SYNCHRONOUS_GUEST_ES_REDECODE.md)
- [P3.14.1](BLOCKER_004_P3141_FABLE_SYNC_MPEG_AUDIT.md)
- [P3.14.2](BLOCKER_004_P3142_VIBUF_CONSUMPTION_AND_OWNERSHIP.md)
- [P3.15](BLOCKER_004_P315_GETPICTURE_PRESENTATION_CONTRACT.md)
- [P3.15.1](BLOCKER_004_P3151_GUEST_PRESENTATION_TRACE.md)
- [P3.15.2](BLOCKER_004_P3152_MOVIE_TAG_CHAIN_IMAGEADDR_DATAFLOW.md)
- [P4.0F](BLOCKER_004_P40_FABLE_GS_PRESENTATION_CAUSAL_BASELINE.md)
- [P4.0.1](BLOCKER_004_P401_MOVIE_DISPLAY_ENV_RECONCILIATION.md)
- [P4.0.2](BLOCKER_004_P402_SCEGSSETDEFDBUFFDC_ROOT_CAUSE.md)
- [P4.1](BLOCKER_004_P41_SCEGSSETDEFDBUFFDC_DISPFB0_ZERO_FIX.md)
- [P4.1F](BLOCKER_004_P41F_DISPFB0_FIX_AND_RESIDUAL_FLICKER_AUDIT.md)
- [P4.1.1](BLOCKER_004_P411_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE.md)
- [P4.1.1R](BLOCKER_004_P411R_P314_BASELINE_REPRODUCIBILITY.md)
- [P4.1.1B](BLOCKER_004_P411B_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE_RETRY.md)
- [P4.1.2](BLOCKER_004_P412_FABLE_FBPA0_PARTIAL_UPLOAD_ROOT_CAUSE_AUDIT.md)
- [P4.1.3](BLOCKER_004_P413_SCEGSSETDEFDBUFFDC_DRAWENV_FRAME_FIX.md)
- [P4.1.4](BLOCKER_004_P414_FABLE_CLEAN_PRE_PSS_BLACK_SCREEN_ROOT_CAUSE.md)
- [P4.1.5](BLOCKER_004_P415_SCEGSSETDEFDBUFFDC_DRAWENV_SECOND_BUFFER_FIX.md)
- [P4.1.6](BLOCKER_004_P416_FABLE_ORIGINAL_SCEGSSETDEFDBUFFDC_DRAWENV_ORACLE.md)
- [P4.1.7](BLOCKER_004_P417_PRE_PSS_SINGLE_BUFFER_PRESENTATION_COHERENCE.md)
- [P4.1.8](BLOCKER_004_P418_ASTRA_VISUAL_REGRESSION_TIMELINE_COMPARATIVE_AUDIT.md)
- [P4.1.9 Astra](BLOCKER_004_P419_ASTRA_ORIGINAL_UI_DBUFF_CONDITIONAL_TAIL_ORACLE.md)
- [P4.1.9 addendum](BLOCKER_004_P419_ADDENDUM_MANUAL_ORACLE_COMPLETION.md)
- [P4.1.10](BLOCKER_004_P410_SCEGSSETDEFDBUFFDC_CONDITIONAL_TAIL_PARITY_FIX.md)
- [P4.2](BLOCKER_004_P42_FABLE_MPEG_ES_RING_RECIRCULATION_ROOT_CAUSE.md)
- [P4.2.1](BLOCKER_004_P421_MPEG_DEMUX_VIBUF_BACKPRESSURE_FIX.md)
- [P4.2.2](BLOCKER_004_P422_VIBUF_BLOCK_BYTE_ACCOUNTING_ROOT_CAUSE.md)
- [P4.2.3](BLOCKER_004_P423_MPEG_DEMUX_CALLBACK_COMPLETION_OWNERSHIP_FIX.md)
- [P4.2.4](BLOCKER_004_P424_MPEG_END_OF_STREAM_VIBUF_DRAIN_BEFORE_DECODER_FLUSH.md)
- [P4.2.4 clasificación](BLOCKER_004_P424_FIRST_DIVERGENCE_VISUAL_CLASSIFICATION.md)
- [Q6](BLOCKER_004_Q6_MPEG_HOST_RGBA_VS_GUEST_POST_GETPICTURE_ORACLE.md)
- [Q7](BLOCKER_004_Q7_GS_STAGE_FIRST_CORRUPTION_ORACLE.md)
- [Q8](BLOCKER_004_Q8_PCSX2_MOVIE_GS_DISPLAY_STATE_ORACLE.md)
- [Baseline limpio](BLOCKER_004_CLEAN_VISUAL_TIMING_BASELINE.md)
- [Q10](BLOCKER_004_Q10_FIELD_BOB_PRESENTATION_ORACLE.md)
- [Q10.1](BLOCKER_004_Q10_1_FIELD_PRESENTATION_FIX.md)

## 3. Checkpoint de desarrollo Main Menu — DEVSTATE (2026-09-24 – 10-02)

| ID | Problema | Descubrimiento principal | Estado | Documento |
|---|---|---|---|---|
| DEVSTATE_001 | ¿se puede guardar/restaurar el estado en Main Menu? | auditoría de arquitectura y gate de fase | cerrado | [DEVSTATE_001_MAIN_MENU_CHECKPOINT.md](DEVSTATE_001_MAIN_MENU_CHECKPOINT.md) |
| DEVSTATE_001A | punto seguro | factibilidad del *safe-point* | cerrado | [DEVSTATE_001A_MAIN_MENU_SAFEPOINT_FEASIBILITY.md](DEVSTATE_001A_MAIN_MENU_SAFEPOINT_FEASIBILITY.md) |
| DEVSTATE_002 | formato | diseño del serializador | normativo | [DEVSTATE_002_CHECKPOINT_SERIALIZATION_DESIGN.md](DEVSTATE_002_CHECKPOINT_SERIALIZATION_DESIGN.md) |
| DEVSTATE_003A–C | implementación | núcleo, scheduler/GS y HLE completo; cold load hasta Main Menu | cerrado | [003A](DEVSTATE_003A_CHECKPOINT_CORE_IMPLEMENTATION.md), [003B](DEVSTATE_003B_SCHED_GS_SAVE_BOUNDARY.md), [003C](DEVSTATE_003C_COMPLETE_HLE_AND_COLD_LOAD.md) |
| DEVSTATE_003 | promoción | parche `DEVSTATE_003_main_menu_checkpoint_v1` | **versionado** | [DEVSTATE_003_CHECKPOINT_PROMOTION.md](DEVSTATE_003_CHECKPOINT_PROMOTION.md) |
| DEVSTATE_003D | un relink invalidaba el checkpoint v1 | formato v2: identidad de compatibilidad de estado frente a build ID de procedencia | **versionado** | [DEVSTATE_003D_CHECKPOINT_COMPATIBILITY_ID.md](DEVSTATE_003D_CHECKPOINT_COMPATIBILITY_ID.md) |

## 4. GAMEPLAY_001 — de Main Menu al primer frame jugable (2026-10-02 – 10-14)

| ID | Problema | Descubrimiento principal | Estado | Documento |
|---|---|---|---|---|
| GAMEPLAY_001 (180 s) | pantalla negra tras NEW GAME | bucle caliente en `Eff_amm_set` (hilo 7) | clasificado | [GAMEPLAY_001_MAIN_MENU_TO_FIRST_PLAYABLE_FRAME.md](GAMEPLAY_001_MAIN_MENU_TO_FIRST_PLAYABLE_FRAME.md) («Observación de 180 s») |
| GAMEPLAY_001 s1/s3 | ¿por qué no termina el bucle? | `$s3 = 0xFFFFFFFF80000000` leído de un buffer `fno=2 mode=2` no rellenado | mecanismo demostrado | ídem («Contadores del bucle») |
| GAMEPLAY_001C | ¿qué hace ORIGINAL con `mode=2`? | oráculo PINE: copia el payload de `PL01.PLD` desde el sector 1 y `recv=0xC5F20` | **primera divergencia demostrada** | ídem («GAMEPLAY_001C») |
| GAMEPLAY_001D | implementar `mode&2` | descriptores tipo 0/3 → EE; `0xFF` byte exacto; nuevo bloqueo en `0x103` (tipo 1) | implementado (**local**) | ídem («GAMEPLAY_001D») |
| RET0_AUDIT | ¿los 20 `ret0` se alcanzan? | 1544 `JAL` reales; `capVu0MulMatrix2` es el primer `ret0` alcanzado | cerrado | [GAMEPLAY_001_RET0_AUDIT.md](GAMEPLAY_001_RET0_AUDIT.md) |
| RET0_FIRSTCALL | primera llamada a `capVu0MulMatrix2` | nativa = oráculo ORIGINAL (64 B); `RET0_COUNT = 19` | **validado (local)** | ídem («RET0_FIRSTCALL cerrado») |
| GAMEPLAY_001E | `0x103` mixto EE/IOP/SPU | semántica IRX + oráculo de 4 efectos; ABI 2 del checkpoint | implementado (**local**) | [GAMEPLAY_001E_CDMODULE_MIXED_EE_IOP_SPU.md](GAMEPLAY_001E_CDMODULE_MIXED_EE_IOP_SPU.md) |
| GAMEPLAY_001F | 19 `ret0` + `0x118`/`mode=0xA` | grupos A/B/C; 7 defectos del traductor VU0; modelo CDMODULE 14/14 | auditoría cerrada | [GAMEPLAY_001F_RET0_BATCH_AUDIT.md](GAMEPLAY_001F_RET0_BATCH_AUDIT.md) |
| GAMEPLAY_001G | CDMODULE restante + modo sombra | coincide con ORIGINAL hasta `0x32`; falta `0x232`; Add/Sub 400/400 EXACT | implementado (**local**) | [GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md](GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md) |
| GAMEPLAY_001H | ¿por qué no se pide `0x232`? | **VIF1 CHCR.TTE**: etiquetas REF pierden VIFcodes → DIRECT falso → bloqueo GS; corrección validada 4/4; `vf0.w = 0` en hilos | causa raíz demostrada; corrección **experimental local** | [GAMEPLAY_001H_VIF1_TTE_ROOT_CAUSE.md](GAMEPLAY_001H_VIF1_TTE_ROOT_CAUSE.md) |
| Seguimiento `ret0` | estado de las 20 funciones | tabla viva | vivo | [GAMEPLAY_001_RET0_RESTORATION_STATUS.md](GAMEPLAY_001_RET0_RESTORATION_STATUS.md) |
| GAMEPLAY_001I | promoción TTE, A/B Add/Sub, origen de `vf0` | parche TTE en `patches/` + lock, tests +3; Add/Sub nativas (A/B 2+2 sin regresiones; 17 `ret0`); `vf0 = 0` por creación de contexto (`StartThread`/invocaciones); ecossin 600/600 con `DMC_VF0_FIX` | cerrada; **publicada en la rama `gameplay-001i`** (parches 14 CDMODULE/ABI 2 y 15 TTE, lock `6bea2eb0`) | [GAMEPLAY_001I_TTE_PROMOTION_ADD_SUB_VF0.md](GAMEPLAY_001I_TTE_PROMOTION_ADD_SUB_VF0.md) |
| GAMEPLAY_001J | negro tras la fachada; cinemática de la oficina detenida; silencio total; rendimiento | Parche 16 `vf0` (oficina 3D visible). La cinemática esperaba a `XagChkPlay` del driver de sonido TSNDDRVM, que faltaba para DMC: servicio reconstruido del IRX (parche 17); la cinemática avanza hasta el final de su script (una corrida larga) y la voz XAG suena. Perfil: intérprete VU1 ~83 %, ~3–4 VSync/s. Parche 18: ruta F9 y disparador de checkpoint | **cerrada** (parches 16–18 preparados; nuevo bloqueo `sceDmaRecvI`/`Movie_texture`) | [GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md](GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md) |
| GAMEPLAY_001K | rendimiento: intérprete VU1 ~92 % del tiempo de host en la oficina | Captura de microprogramas (una imagen, `a0dbee2aeac4dafa`; 98 pares calientes) y banco `vu1_replay` (3 779/3 779 exactas). Generador propio con «scoreboard compilado»: 10,2× offline, 0 diferencias. Despachador `PS2X_VU1_NATIVE` con rollback y Verify (parche 19); código generado localmente desde el ELF (`make_vu1c.py`). Oficina 3,29 → 12,48 VSync/s; Verify en el juego: 0 diferencias | **cerrada, fusionada en `master` (PR #4)** (parche 19) | [GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md](GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md) |
| GAMEPLAY_001L | `sceDmaRecvI` / `Movie_texture`; después, personajes y geometría de la oficina | IPU IDEC + DMA SPR/IPU (parche 20); servidores RPC del IOP fuera de la RAM del EE (21); recorrido DMA completo sin límite de 4096 tags (22); `CLIP`/`DIV`/`FTOI` VU0 en el traductor (23); `UNPACK V4-5` de los pesos de skinning (24); `drained()` del sustituto MPEG sin FFmpeg (25); `ecossin` y `Get_light_str` nativas (15 `ret0`). La ruta pasa de `0x231` a la escena del castillo; en la oficina se ven Trish y el escenario, sin cuña negra | **cerrada, en revisión** (rama `gameplay-001l`; abiertos: franja horizontal de presentación, 6 casos `InterpNode 0/0`, 7 funciones de recorte experimentales; sin primer frame jugable) | [GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md](GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md) |
| (histórico, 001L) siguiente | franja horizontal de presentación; después PERF_001 | — | cumplido (filas siguientes) | [GAMEPLAY_CURRENT_STATUS.md](GAMEPLAY_CURRENT_STATUS.md) §8–9 |
| VISUAL_001 | franja horizontal y banda verdosa de la presentación | HLE de libgraph para `DISPLAY`/`PMODE`/`SMODE2` y composición de los dos circuitos del PCRTC (parches 26 y 27) | integrado (PR #6) | [VISUAL_001_LETTERBOX_BAND.md](VISUAL_001_LETTERBOX_BAND.md) |
| PERF_001 | rendimiento en la oficina | perfil por subsistema; 11 entradas VU1 compiladas con `/d2OptimizeHugeFunctions` (P1-A, +17 %); atajo bilineal de fracción cero (parche 28, +5,3 %); 6,76 VSync/s | integrado (PR #7 y #8) | [PERF_001_BASELINE.md](PERF_001_BASELINE.md) |
| GAMEPLAY_002 | acceso al gameplay | punto seguro de checkpoint en gameplay (parche 29); checkpoint del castillo; **FIRST_PLAYABLE_FRAME** (definición limitada) | integrado (PR #10) | [GAMEPLAY_002_FIRST_PLAYABLE_DIAGNOSIS.md](GAMEPLAY_002_FIRST_PLAYABLE_DIAGNOSIS.md) |
| GAMEPLAY_003 | Dante atraviesa el suelo al saltar | `CFC2 $vi17` leía siempre 0: las FMAC de VU0 no actualizaban MAC; corrección general (parche 30); salto y aterrizaje confirmados | integrado (PR #10) | [GAMEPLAY_003_JUMP_COLLISION_DIAGNOSIS.md](GAMEPLAY_003_JUMP_COLLISION_DIAGNOSIS.md) |
| PERF_002 | rendimiento en el castillo | línea base de cinemática y gameplay (4,62 VSync/s); GS 55 % y VU1 38 % del hilo; C1: `exactFlags` sin `_ldsign` (parche 31, +5,2 % atribuible, A/B/B/A) | integrado (PR #11, parche 31) | [PERF_002_CASTLE_BASELINE.md](PERF_002_CASTLE_BASELINE.md) |
| PERF_003 | viabilidad de optimizaciones estructurales | GS Replay; ZTE (parche 32); despacho de VRAM (parche 33); GS-4 por `PROT3W`/`LWU` en el EE (parche 34); experimentos E1, C2a-3, C2b-2 y C2b-3 descartados | integrado (PR #12) | [PERF_003_ARCHITECTURE_FEASIBILITY.md](PERF_003_ARCHITECTURE_FEASIBILITY.md), [PERF_003_GS_OPEN_ISSUES.md](PERF_003_GS_OPEN_ISSUES.md) |
| VISUAL_007–009 | defectos visuales tras el parche 34; puntos del cielo | auditoría con PCSX2; doble cobertura de aristas compartidas con mezcla aditiva (11/11 puntos); regla semiabierta validada offline | cerrado | [VISUAL_007_009_GS_INVESTIGATIONS.md](VISUAL_007_009_GS_INVESTIGATIONS.md) |
| VISUAL_010 | regla de cobertura de triángulos | parche 35 (cobertura semiabierta), tests y nuevas referencias de GS Replay | integrado (PR #13) | [VISUAL_010_GS_TRIANGLE_COVERAGE.md](VISUAL_010_GS_TRIANGLE_COVERAGE.md) |
| PERF_004A–E | rendimiento con 35 parches y GS asíncrono | línea base (GS 50–53 %); prototipo SPSC; 0 barreras en dos cinemáticas; integración ×1,64–1,96; memoria retenida reducida | cerradas; su resultado es el parche 36 (PERF_004F) | [PERF_004_PROGRESS.md](PERF_004_PROGRESS.md) (entrada), [A](PERF_004A_RUNTIME_BASELINE.md), [B](PERF_004B_ASYNC_GS_PROTOTYPE.md), [C](PERF_004C_GS_SYNCHRONIZATION.md), [D](PERF_004D_ASYNC_GS_INTEGRATION.md), [E](PERF_004E_ASYNC_GS_HARDENING.md) |
| PERF_004F | memoria en vuelo del GS asíncrono con la cola llena (Opciones) | presupuesto de bytes de subida pendientes (32 MiB; una subida mayor entra sola); 85/85 tests; Replay y checkpoints idénticos; Opciones 78,8 → 32,0 MB pendientes | parche 36 propuesto (opcional, desactivado por defecto) | [PERF_004F_GS_QUEUE_BYTE_BUDGET.md](PERF_004F_GS_QUEUE_BYTE_BUDGET.md) |
| PERF_005–012 | cuellos de botella con 42 parches; GS en GPU | GS software 88–124 ms y VU1 52–93 ms por VSync; bandas CPU exactas pero ×2,30 (NO-GO); entradas VU1 `0x20e0`/`0x2c10` promovidas (PR #23); paraLLEl-GS reproduce dumps de PCSX2 y el GIF nativo; fallo IMAGE partido del frontend CPU; backend GPU opcional en el juego: oficina 6,7 → 13,4 y castillo 5,3–5,7 → 10,1–12,0 fields/s | GPU: **prototipo experimental** en `experiment/gs-vulkan-spike`, no en `master`; congelación intermitente de la presentación, sin guardado de checkpoints en modo GPU; parche 43 sin autorizar | [GPU_GS_MIGRATION_STATUS.md](GPU_GS_MIGRATION_STATUS.md) (informes completos locales) |
| AUDIO_001 / AUDIO_002-0 | estado del audio; contabilidad de comandos; pasos de Dante mudos | solo suena la voz XAG; EE→IOP sin pérdidas; los pasos se descartan en el EE porque `SdrGetState(0x80000006)` cae en el fallback de RPC (0); en el IRX es el estado del puerto (1 = TQ, 2 = SQ), igual a la tabla `0x742C30[4..9]` en los savestates de PCSX2 | causa localizada; **corrección no implementada** | [AUDIO_002_SDRGETSTATE_PORT_STATES.md](AUDIO_002_SDRGETSTATE_PORT_STATES.md) |
| AUDIO_002-1/2 | XAG por reloj de host y cola sin límite; sin referencia determinista | mezclador en el hilo del guest (960 frames por tick PAL), anillo SPSC acotado, WAV determinista, modos `guest`/`free`/`off`; 18/18 y 85/85; WAV del castillo bit a bit frente a un decodificador independiente; checkpoints 12/12; rendimiento ±2,5 % | parche 37 propuesto (experimental; ruta anterior con `PS2X_AUDIO_MIXER=0`); PCSX2 en vivo no medido | [AUDIO_002_1_2_MIXER_CLOCK.md](AUDIO_002_1_2_MIXER_CLOCK.md) |
| AUDIO_002-3 | la voz XAG ignora volumen, volumen maestro y fundidos; sigue sonando tras saltar un evento | semántica del IRX (registro del canal, `xag_atick` a 240 Hz inferido, nivel lineal y paneo de seno); fundido de salida → `xag_stop` (estado 0); WAV con fundido idéntico a una referencia independiente; 29/29 y 85/85 | parche 38 propuesto (fase del atick elegida, rampa anti-clic de 200 frames) | [AUDIO_002_3_XAG_VOLUME.md](AUDIO_002_3_XAG_VOLUME.md) |
| AUDIO_002-4 | un checkpoint restaura el estado lógico XAG pero no la fuente: el juego ve la voz «sonando» y no suena nada | payload TSNDDRVM v4 (volumen completo, posición, identidad del clip, hash del decodificador y del remuestreador; tipo «rampa final»); relanzamiento en el primer RPC por reproducción determinista con hash verificado; v2 reconstruido desde `playStartTick`; WAV restaurado idéntico a la continua (mitad de voz, fundido, v3) y v2 de la oficina sin diferencias frente a un decodificador independiente; prueba aislada del final de voz y de la cola del fundido idéntica; 31/31 | parche 39 propuesto; los exes de 37/38 rechazan v4; final de voz no validado en el juego (bloqueo de punto seguro del GS) | [AUDIO_002_4_XAG_CHECKPOINTS.md](AUDIO_002_4_XAG_CHECKPOINTS.md) |
| AUDIO_002-5 | las películas PSS suenan en silencio | el juego calcula el área libre como `(status & 0xFFFFFF) − iopBuff` y el heap IOP simulado entrega `0x04000000`: tras la precarga no envía nada; además, `BlockTransStatus` avanzaba por consulta y el demux descartaba los PES de audio rechazados. Alias de 24 bits del heap SIF, reloj ADMA por tiempo del guest, fuente `Pss` y retención del PES; PCM idéntico a una referencia extraída de la ISO; WAV determinista; 551 tests (sin variables, mismos veredictos que con 39 parches) | parche 40 propuesto, **experimental y opt-in** (`PS2X_IOP_HEAP_ALIAS` + `PS2X_SD_ADMA`); salida audible con saltos por la cadencia de 60 Hz; ganancia SPU2 sin oráculo; 21 + 2 tests de upstream fallan en el modo experimental por diseño | [AUDIO_002_5_PSS_ADMA.md](AUDIO_002_5_PSS_ADMA.md) |
| SCHED_DEBT | ráfagas de unos 180 fields/s tras escenas lentas o paradas del host; audio PSS recortado tras ellas | el plazo de pared de cada VBlank se encadena como «anterior + periodo» y la deuda no tiene límite. Además, la cadencia de 60 Hz con contenido PAL es una causa separada de los saltos continuos. Límite opcional `max(anterior, ahora − L)` solo en el plazo de pared; L50: sin ráfagas ni recortes tras paradas de hasta 2 s; WAV idénticos; 547/555 tests (los mismos 8 fallos) | parche 41 propuesto, **experimental y opt-in** (`PS2X_SCHED_MAX_HOST_LAG_MS`, 50 recomendado); **no corrige los 60 Hz del contenido PAL** (fase aparte); L50 medido en una sola máquina | [SCHED_DEBT_HOST_LAG.md](SCHED_DEBT_HOST_LAG.md) |
| SCHED_PAL_001–004 | audio PSS recortado de forma continua (16,7–17,7 %) con contenido PAL | el planificador emite VBlanks a 60 Hz aunque DMC declara PAL (`sceGsResetGraph` omode 3, tick 10); el modo declarado no sobrevivía a un checkpoint. Perfil opcional: 20 000 µs = 5 898 240 ciclos cuando el guest declara PAL (`auto`) o forzado (`PS2X_SCHED_VBLANK_HZ`); SCHED v2 de checkpoint con el modo (formato global v2, identidad `5243f27f…`, v1 aceptado como modo desconocido, exes anteriores rechazan v2); rebase sobre el parche 41 con una sola programación del VBlankStart; 564/572 tests (los mismos 8 fallos), selftest 97/0; demo `0x234` desde un checkpoint v2 con `auto` + L50: PCM idéntico a la ISO, 0 recortes en la corrida validada | parche 42 propuesto, **experimental y opt-in**; L50 medido en una máquina; respuesta visible al mando no verificada; VBlank de 500 µs, `CSR.FIELD`, PAL no entrelazado y `SetTargetFPS(60)` sin cambios; las paradas del dispositivo de audio del host siguen pudiendo recortar | [SCHED_PAL_VIDEO_PROFILE.md](SCHED_PAL_VIDEO_PROFILE.md) |
| PERF_012C | coste del VU1 compilado: los flags FMAC (`exactFlags`/`productSticky`) son ≈51 % del código VU1 | vía rápida exacta por exponente del resultado (E1a): 81–82 % de los resultados y productos, demostrada y sin discrepancias en ≈556 M casos; verify estricto 0/0/0 en oficina y castillo; VU1 −10,1 / −11,6 ms por field (×1,16 fields/s con GS en GPU); `.text` VU1 +47 %; requiere `/d2OptimizeHugeFunctions`; E1b (ceros exactos) exacto pero más lento, descartado | opción `make_vu1c.py --fast-flags`, desactivada por defecto (rama `perf/vu1-fast-flags-e1`) | [PERF_012C_VU1_FAST_FLAGS.md](PERF_012C_VU1_FAST_FLAGS.md) |
| CDMODULE_001 (E, F) | menús de estado sin texturas; ficha del orbe sin imagen | el HLE rechazaba `mode=0`, no enrutaba `fno=7` (`CdItemRead`) y devolvía en `fno=8` el `EE_TransSize` anterior: el juego calculaba mal el destino de la imagen grande. Semántica de `CdReadProc` confirmada con PCSX2 (`0x48C60`, `0x912CB0`, `mode=5`); parche 44 y 15 tests. El defecto de dibujo de los menús es posterior a la carga (VISUAL_011) | parche 44; en el juego, validado en una compilación de pruebas con GS por GPU y el 43 | [CDMODULE_001_ITEM_RESOURCE_LOADING.md](CDMODULE_001_ITEM_RESOURCE_LOADING.md) |
| VISUAL_011 (B) | inventario sin color (marcos azules, sin nombres/iconos, estrella solo contorno); logo CAPCOM negro; pantalla LOAD de la tarjeta sin colores | los stubs HLE `sceGsExecLoadImage/StoreImage` multiplicaban por 8 la dirección de bloque de libgraph: las CLUT de `Tim2LoadClut` iban a `(8·CBP)&0x3FFF` y el GS leía ceros en `CBP`. Primera divergencia en el paquete GIF del stub; diagnóstico de una línea causal con GS por CPU y por GPU | parche 45; en el juego, validado en una compilación de pruebas con GS por GPU y el 43 | [VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md](VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md) |
| VISUAL_012A (A1, A2) | sobreiluminación de personajes y objetos con luces puntuales (cara y pelo blancos, abrigo rosa, espada blanca; puerta y moto iluminadas); destellos al cruzar una luz su radio | el stub HLE `sceVu0ScaleVector` usaba `a2` cuando `f12 == ±0`; libvu0 `0x102D80` solo usa `f12`. `Get_light_str` vale 0 fuera del radio y `a2` tiene el color de otra luz: ×40–×58 en vez de 0. Primera divergencia en el vector de color que escribe el stub (EE, antes del GS); B = PCSX2 en caras, pelo, espada y Trish | parche 46; en el juego, validado en una compilación de pruebas con GS por GPU y el 43; el fuego/efectos aditivos divergen aparte (VISUAL_013) | [VISUAL_012A_VU0_SCALEVECTOR_LIGHTING.md](VISUAL_012A_VU0_SCALEVECTOR_LIGHTING.md) |
| VISUAL_012B (B1, B2) | faltan o salen mal fuego, humo, chispas y polvo (explosión de la moto, llamas detrás de Trish, puerta del castillo); resplandor y haz naranjas planos | `vrnext.x vf5,R` traducido no escribía `ft` y avanzaba un xorshift inventado; `VRINIT` sembraba un LCG; R por contexto EE. Toda la aleatoriedad de DMC pasa por `Rand_set*`. Semántica por la consola (#439) y PCSX2; R único por VU0 (el kernel no lo guarda); con R corregido los efectos coinciden con PCSX2 (fuego tras Trish RGB 129/56/19 frente a 121/42/19) | parche 47; exige regenerar 5 funciones; en el juego, validado en una compilación de pruebas con GS por GPU y el 43; VISUAL_013 cerrada parcialmente (fuego, explosión, haz y tinte naranjas, humo, puerta); IA, daño y combate no validados en partida | [VISUAL_012B_VU0_R_REGISTER.md](VISUAL_012B_VU0_R_REGISTER.md) |

### Fichas de fases sin documento propio (resumen; detalle en la nota GAMEPLAY_001)

- **GAMEPLAY_001C:**
  - Evidencia: PCSX2 2.8.2 con PINE de solo lectura y la ISO.
  - HECHO:
    - mismo request en ORIGINAL y RECOMP (`0xFF`, `LBA 0xEA547`, `size 0xC6800`, `dst 0xD3CE20`, `mode 2`);
    - ORIGINAL copia `PL01.PLD[0x800:]` y responde `0xC5F20`;
    - RECOMP no maneja `mode=2`, deja el destino sin escribir y entra en un bucle caliente en `Eff_amm_set`.
  - Causa raíz: `mode=2` no implementado en el HLE.
  - Evidencia local: `analysis/local/gameplay_001c/` (`pine_oracle.py`, `pine_oracle.log`, `iso_lba.py`).
- **GAMEPLAY_001D:**
  - Implementación de `mode&2` para tipos 0/3; rechazo explícito de tipos 1/2 antes de mutar EE.
  - Validación: `0xFF` `payloadVerify=byte-exact`, `recv=0xC5F20`; `Eff_amm_set` hace 3+4+3 iteraciones,
    como ORIGINAL.
  - Siguiente bloqueo: `0x103` tipo 1.
  - Ejecutable `38e6b964…166d0a`.
  - Evidencia local: `analysis/local/gameplay_001d/`.
  - Código: `cdmodule.cpp`; desde 2026-10-14, parche 14 (`GAMEPLAY_001D_001G_cdmodule_mode2_sound_abi2.patch`).
- **RET0_FIRSTCALL:**
  - Primera llamada `Md_jnt_info_set@0x252F40 → capVu0MulMatrix2@0x1A0080`.
  - El AFTER nativo (64 B) coincide con el oráculo ORIGINAL (SHA-256 `ddbdd3bb…9a47`).
  - Se retiró solo ese `ret0`.
  - Evidencia local: `analysis/local/ret0_firstcall/`.

## 5. Correcciones y retractaciones registradas

| Corrección | Dónde se documenta |
|---|---|
| «0 llamadores JAL» de los 20 `ret0` → 1544 `JAL` reales | [GAMEPLAY_001_RET0_AUDIT.md](GAMEPLAY_001_RET0_AUDIT.md) |
| Grupos `ret0` A=10/B=7 → A=9/B=8 (`Calc_scr_light`) | [GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md](GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md) |
| «`SdrGetState`: eco del argumento» → el fallback pone `recv` a cero | [GAMEPLAY_001H_VIF1_TTE_ROOT_CAUSE.md](GAMEPLAY_001H_VIF1_TTE_ROOT_CAUSE.md) |
| «VU1 reserved `0xFFFFFFFB`» → centinela de desbordamiento XGKICK | ídem |
| Origen de los 0,56 s de `0x32 → 0x232` (PINE 001C, no 001G) | ídem |
| Límites Ghidra de `SndSceneBgmStart` (16 B) frente a `.symtab` (628 B) | ídem |
| Capturas PINE de IOP a cero en 001E → ruta de lectura PCSX2 inválida | [GAMEPLAY_001E_CDMODULE_MIXED_EE_IOP_SPU.md](GAMEPLAY_001E_CDMODULE_MIXED_EE_IOP_SPU.md) |
| Capturas pasivas de ventana en 001G → escritorio, inválidas | [GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md](GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md) |
| Parche TTE mínimo de 001H «suficiente» → requería también conservar TTE en `sceDmaSend` | [GAMEPLAY_001I_TTE_PROMOTION_ADD_SUB_VF0.md](GAMEPLAY_001I_TTE_PROMOTION_ADD_SUB_VF0.md) |
| Origen de `vf0.w = 0` «`StartThread` o checkpoint (UNKNOWN)» → creación de contexto; el checkpoint solo lo perpetúa | ídem |
| AUDIO_001: traza `[IOP/RPC trace:unhandled]` «inactiva» → activa; bloqueo de los pasos por `SdrGetState(4)` → por `0x80000006` | [AUDIO_002_SDRGETSTATE_PORT_STATES.md](AUDIO_002_SDRGETSTATE_PORT_STATES.md) |
| AUDIO_002-1/2: primera prueba de `WM_CLOSE` «con voz en curso» → el worker ya había terminado; repetida a mitad de clip | [AUDIO_002_1_2_MIXER_CLOCK.md](AUDIO_002_1_2_MIXER_CLOCK.md) |
| AUDIO_002-4: guardar en la rampa final tras una parada por fundido «diferencia teórica» → defecto real (restauración y ejecución continua), corregido en r2; relanzar el worker `free` en el primer RPC «basta» → el dispositivo aún no está abierto, reintento de 2 s; coste de relanzamiento «0,1–0,3 s» (estimado) → 1,7–122,7 ms medidos | [AUDIO_002_4_XAG_CHECKPOINTS.md](AUDIO_002_4_XAG_CHECKPOINTS.md) |
| AUDIO_002-5: retorno ignorado de los callbacks de audio «secundario» → un paquete perdido desalinea L/R (c1); «hacen falta las dos variables» solo documentado → c3 con solo ADMA detenía la intro en silencio, corregido en r2; los 2 tests de `sceSdRemote` «ya fallaban» y «no hay build de `ps2xTest`» → la suite se construyó y pasan con 39 parches | [AUDIO_002_5_PSS_ADMA.md](AUDIO_002_5_PSS_ADMA.md) |
| SCHED_PAL_001/002 → SCHED_DEBT: «pasar a 50 Hz basta» → refutado, la deuda de pared produce ráfagas también a 50 Hz; tests DEBT dependían del periodo de 60 Hz → corregidos (periodo constante); 24 fallos «nuevos» → ejecución sin las variables del arena; marcas de tiempo del diagnóstico con 6 cifras → repetidas en coma fija | [SCHED_DEBT_HOST_LAG.md](SCHED_DEBT_HOST_LAG.md) |
| SCHED_PAL_002–004: persistir el modo en `SMODE1.CMOD` → descartado (SCHED v2); «`run()` hace `reset()` antes de `loadFull`» → falso, solo en frío; recortes residuales de PAL3 «por la ráfaga tras la carga» → confirmado con DEBT (0/4 frente a 7/7), más paradas del dispositivo de audio del host; guion START/CROSS «lleva a la demo» → entra en NEW GAME; tasas del monitor por muestra → alias, sustituidas por el reloj del dispositivo | [SCHED_PAL_VIDEO_PROFILE.md](SCHED_PAL_VIDEO_PROFILE.md) |
| CDMODULE_001: «el `fno=7` hereda `mode=0`» → `CallCdModule` escribe 5; expectativa de `mode=0xA` en una prueba → el IRX salta la pareja de sonido; `dest_no_match` del vigilante PINE → reutilización del búfer y reescritura de `GsTex0` por `Tim2Load*`, no corrupción | [CDMODULE_001_ITEM_RESOURCE_LOADING.md](CDMODULE_001_ITEM_RESOURCE_LOADING.md) |
| PERF_012B → PERF_012C: «ningún microprograma lee MAC/status» → cierto solo para el código alcanzable desde las entradas compiladas; la imagen tiene 3 `FMAND` (`0x0740`, `0x2500`, `0x3110`), así que MAC/status deben seguir siendo exactos | [PERF_012C_VU1_FAST_FLAGS.md](PERF_012C_VU1_FAST_FLAGS.md) |

## 6. Política documental

Ninguna fase se considera documentalmente cerrada si sus hallazgos solo existen en `analysis/local/`. El
procedimiento completo está en [GAMEPLAY_CURRENT_STATUS.md](GAMEPLAY_CURRENT_STATUS.md) §12. Plantilla de
bloqueo: [BLOCKER_TEMPLATE.md](BLOCKER_TEMPLATE.md).
