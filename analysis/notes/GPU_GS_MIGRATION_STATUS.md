# Migración del GS a GPU (paraLLEl-GS / Vulkan): estado y referencia

- **Fecha:** 2026-12-07 (cierre de PERF_012).
- **Rama:** `experiment/gs-vulkan-spike`. Este documento acompaña al commit que guarda el prototipo.
- **Estado del backend GPU:** **prototipo experimental, opcional y desactivado por defecto.**
  - No es estable ni está autorizado para `master`.
  - No cambia la ruta de producción mientras no se compile con `DMC_ENABLE_PGS=ON` **y** se ejecute con
    `DMC_GS_BACKEND=pgs`.

Clasificación: **HECHO** (medido u observado), **INFERENCIA**, **HIPÓTESIS**, **UNKNOWN**. Las cifras son de las
corridas citadas y no deben extrapolarse a otras escenas ni a otro hardware.

> **Sobre las referencias.** Los informes completos de PERF_005 a PERF_012 y sus evidencias están en `analysis/local/`,
> que Git ignora (`.gitignore`, `/analysis/local/`). **Solo existen en el disco de desarrollo.** Este documento resume
> sus resultados para que el estado se pueda retomar desde un clon. El respaldo externo se describe en el §9.

## 1. Estado general

### 1.1 Proyecto

| Elemento | Valor |
|---|---|
| Proyecto | DMC-Recomp: recompilación estática de *Devil May Cry* (2001) de PS2 a PC nativo con PS2Recomp |
| Juego | PAL Europa, `SLES_503.58`, versión 1.02 |
| ELF | SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008` |
| Estado del juego | **no jugable** (README). Los checkpoints de desarrollo llegan a la oficina y al castillo |

### 1.2 Arquitectura y objetivo

- **Hoy en producción (HECHO):**
  - el EE es C++ generado;
  - el VU1 se ejecuta en CPU, compilado (`recomp/vu1c`, local) con el intérprete como respaldo;
  - el GS es un **rasterizador software en CPU** (frontend GS de PS2Recomp + `GSRasterBackend`), síncrono por defecto o
    en un hilo propio (`DMC_GS_ASYNC=1`, parche 36).
- **Objetivo de esta línea de trabajo:** **VU1 en CPU + GS en GPU**, manteniendo el GS CPU como ruta seleccionable, de
  referencia y de respaldo.

### 1.3 Ramas

| Rama | Commit | Papel |
|---|---|---|
| `master` | `1e947ad1` (PR #23, incluye PERF_008) | producción. **No contiene nada del backend GPU** |
| `reference/gs-cpu-pre-vulkan` | `1e947ad1` | referencia fija del GS CPU antes de la línea Vulkan. No se toca |
| `experiment/gs-vulkan-spike` | `1e947ad1` + el commit de este hito | prototipo GPU (este documento) |

### 1.4 Vendor y parches

- `vendor/PS2Recomp` en `f03ffbde`: upstream `14b1e5cb` + **42 parches** de `patches/` (`upstream.lock.json`).
- **El prototipo GPU no modifica vendor ni añade parches.**
- **Parche 43** (pasar el PATH GIF al callback del árbitro): **propuesto, no aplicado y sin autorizar** (§5.4).

### 1.5 Qué funciona y qué no (backend GPU)

| Funciona (HECHO, PERF_012) | No funciona o no está validado |
|---|---|
| Arranque desde los checkpoints de la oficina y del castillo con imagen real en la ventana | **Guardar** checkpoints en modo GPU |
| Tráfico GIF nativo PATH1/2/3, incluida la subida IMAGE partida del castillo | Menús, películas, cargas: no probados en modo GPU |
| ×1,7–2,1 fields/s frente al GS CPU en esas escenas | Lecturas de VRAM desde la CPU, local→host, borrados HLE y dibujos de stubs: **contados, no implementados** |
| Respaldo automático al GS CPU si Vulkan no arranca | Letterbox y paridad de campo frente a los parches PCRTC 11/27: sin revalidar |
| Ruta CPU idéntica con la opción desactivada | Presentación estable: **2 congelaciones observadas** (1 de 9 corridas largas en PERF_012 y 1 en la validación de este commit), causa UNKNOWN |

## 2. Historia de los experimentos

Todos con 42 parches y vendor `f03ffbde`. Entre paréntesis, el informe local.
No existe informe PERF_009 en `analysis/local/`.

### PERF_005 — Cuellos de botella (`PERF_005_DIAGNOSIS.md`)

- **HECHO:** las escenas 3D están limitadas por CPU; la GPU está al 0,7–1,3 % y el código EE generado ocupa 2–3 ms por
  VSync.
- **Dos bloques dominan:**
  - el **rasterizador GS software**: 88–124 ms por VSync;
  - el **VU1**: 52–93 ms por VSync.
- **Velocidad**, misma configuración (50 Hz, L50, alias y ADMA):

  | Modo GS | Oficina | Castillo |
  |---|---|---|
  | Síncrono | 6,6 fields/s | 4,9–5,2 |
  | Asíncrono | 10,9 | 7,7–8,5 |

- Las cifras previas «oficina 5,5, castillo 10» venían de clips grabados con modos GS distintos (corrección documentada
  en el informe).

### PERF_006 — Arquitecturas y otros recomps (`PERF_006_ARCHITECTURE.md`)

- **Estudio de código de solo lectura:** BT3-Recomp, el runtime de SotC, KillzoneRecomp, PS2Recomp-Fixer, PCSX2, la
  PR #246 (Z temprano) y la PR #285 de upstream (paraLLEl-GS, WIP).
- **Recomendación de entonces:** paralelizar el GS software exacto (precedente: bandas en el runtime de SotC) y
  descartar «por ahora» paraLLEl-GS y el GS HW de PCSX2. Motivos: no exactos, GIF crudo, checkpoints y techo del VU1.
- **Hipótesis refutada después (se conserva):**
  - **Qué se creía:** que paraLLEl-GS no era viable «por ahora».
  - **Por qué se creía:** coste de integración y falta de exactitud byte a byte frente al GS CPU.
  - **Qué lo cambió:** PERF_007 dio NO-GO por rendimiento a la vía de bandas, y PERF_010–012 demostraron con tráfico
    real que paraLLEl-GS procesa el GIF de DMC y duplica los fields/s.
  - **Estado:** la exactitud byte a byte frente al GS CPU **sigue sin cumplirse ni medirse** en GPU (§5).

### PERF_007 — GS CPU por bandas (`PERF_007_GS_BANDS.md`)

- **Prototipo sobre una copia de GS Replay:** exacto (0 divergencias, unas 1 580 ejecuciones) y determinista.
- **Rendimiento:**
  - castillo con 4 hilos: **×2,30** (objetivo ×2,5);
  - oficina con 4 hilos: ×2,44;
  - con 8 hilos: ×2,62 y ×2,86.
- **Veredicto: NO-GO por rendimiento.**
- **Causas:**
  - el portátil pierde un 22 % por núcleo con 4 núcleos cargados;
  - quedan unos 20 ms de trabajo serie.

### PERF_008 — Entradas VU1 (`PERF_008_VU1_ENTRIES.md`; integrado en la PR #23)

- **Entradas `0x20e0` y `0x2c10`:** son trampolines. Verificación estricta en el juego con 0 divergencias y batería
  oficial idéntica.
- **Veredicto:** **GO**; promovidas en `tools/vu1_replay/dmc_vu1_programs.json` (PR #23, `master` `1e947ad1`).
- **Efecto con GS síncrono:**
  - oficina: +13 % de fields/s;
  - castillo: +10–15 %.

### PERF_010 — paraLLEl-GS con dumps de PCSX2 (`PERF_010_GPU_FEASIBILITY.md`)

- **paraLLEl-GS `cc6184af`** (Granite `16e7395f`): compila sin modificar y corre en la RTX 4060 Laptop y en la iGPU
  AMD.
- **Reproducción de dumps GS auténticos de PCSX2** (castillo y oficina):
  - imagen correcta a simple vista;
  - VRAM idéntica en 16 corridas.
- **Coste en el arnés:**
  - 5,7 y 7,4 ms por VSync de extremo a extremo;
  - GPU 1,9 y 2,5 ms.
- **Precompilación de pipelines en frío:** 38 s en la NVIDIA y 166 s en la AMD. Contamina las medidas si no se espera.
- **Veredicto: GO con alcance.**

### PERF_011 — GIF nativo de DMC-Recomp (`PERF_011_NATIVE_GIF_GPU.md`)

- **Captura temporal del GIF nativo** (ya retirada), reproducida en paraLLEl-GS: castillo y oficina correctos y
  deterministas. **GO.**
- **Hallazgo — el fallo IMAGE del frontend CPU (HECHO):**
  - **El fallo:** el frontend GS software analiza cada paquete GIF desde una etiqueta.
  - **El caso:** en el castillo, una subida IMAGE de 256×256 CT32 llega partida en dos paquetes PATH2 una vez por
    VSync. Los píxeles del segundo se interpretan como comandos A+D.
  - **Efectos:**
    - la textura se pierde;
    - se escribe basura en `DISPFB`/`DISPLAY`/`BGCOLOR`;
    - se generan FINISH, SIGNAL y LABEL falsos.
  - **INFERENCIA:** los «4,42 FINISH por VSync» y los «26 local→host» de PERF_004C son, con alta probabilidad, ese
    artefacto. La vista hardware da 0.
- **Mismo tramo de 2 VSync:**

  | GS | Castillo | Oficina |
  |---|---|---|
  | CPU | 141 ms | 166 ms |
  | paraLLEl-GS | 15 ms | 18 ms |

### PERF_012 — Primer backend GPU dentro del juego (`PERF_012_GPU_RUNTIME.md`)

- **Resultado:** imagen real en la ventana en la oficina y el castillo, y **fields/s ×1,7–2,1** (§4).
- **Sin cambios en vendor.**
- **Veredicto:** GO para seguir hacia un backend GPU completo, con los bloqueos del §5.

## 3. Arquitectura del prototipo

```
 EE (C++ generado) ─ VU1 (CPU: vu1c / intérprete) ─ VIF1 ─ DMA
        │ XGKICK=PATH1      │ VIF1 DIRECT=PATH2     │ DMA GIF=PATH3
        └──────────────► PS2Memory::submitGifPacket(path) ◄──────────┘
                                   │
        ┌──── DMC_GS_BACKEND != pgs (por defecto) ───┐   ┌──── DMC_GS_BACKEND=pgs ────────────────────────┐
        ▼                                            │   ▼
  GifArbiter de vendor ─► GS::processGIFPacket        │  GifArbiter PROPIO (setGifArbiter)
  (frontend CPU) ─► GSRasterBackend (CPU)             │   drain(): orden de prioridad del árbitro
        │                                            │   PATH recuperado por espejo de la cola (§5.4)
        ▼                                            │   1.er paquete: importa VRAM + registros
  imagen CPU ─► ventana raylib                        │   hwFeed: pseudorregistros 0x59–0x5f → GSRegisters
                                                     │   dmcpgs::gifTransfer(path) ─► paraLLEl-GS (Vulkan)
                                                     │     SignalInterface → CSR/SIGLBLID
                                                     │  Hilo de la ventana: Present() ─► flush → vsync →
                                                     │     lectura GPU→CPU síncrona → RGBA8 640×512 → ventana
                                                     └────────────────────────────────────────────────────┘
```

| Componente | Fichero | Función |
|---|---|---|
| Envoltorio de paraLLEl-GS | `runtime/dmc_pgs_core.{h,cpp}` | Sin raylib (raylib choca con `windows.h`/Vulkan). Init de Vulkan, `gifTransfer`, `importState`, `present`, `readVram`, marcas de tiempo; un único mutex |
| Integración con el runtime | `runtime/dmc_gs_pgs.{h,cpp}` | Árbitro GIF, recuperación del PATH, importación, registros, señales, backend de presentación, estadísticas, perro guardián |
| Selección en compilación | `CMakeLists.txt` | `DMC_ENABLE_PGS` (OFF), `DMC_PGS_SOURCE_DIR`, verificación de commits, `/MD` solo para paraLLEl-GS |
| Enganche | `runtime/dmc_overrides.cpp` | `dmcStartPgsBackend(runtime)` bajo `#ifdef DMC_HAVE_PGS`, tras `startDmcGsAsync` |
| Preparación de la dependencia | `scripts/fetch_parallel_gs.py` | Clona paraLLEl-GS en el commit fijado con solo los submódulos necesarios y verifica los 4 commits |

### 3.1 Árbitro GIF y envío por PATH

- **Instalación:** `dmcStartPgsBackend` instala un `GifArbiter` propio con la API pública `memory().setGifArbiter`.
  - Conserva el orden real de `drain()` (orden estable por prioridad de PATH).
  - Cada paquete va **crudo** a `GSInterface::gif_transfer(path, …)` de paraLLEl-GS, que mantiene el estado GIF por
    PATH. Por eso la subida IMAGE partida se procesa bien.
- **El frontend software no recibe paquetes GIF en este modo.**
  - Lo que aún le llega por otras vías se **cuenta**: dibujos de stubs, borrados HLE, `ReadVram`/`WriteVram`,
    local→host.
  - Las subidas nativas (`UploadImage`) se reenvían como GIF.
- **Pseudorregistros 0x59–0x5f de los stubs:** se analizan por PATH y se aplican a `GSRegisters` con la semántica del
  frontend. paraLLEl-GS los trata como no-op.

### 3.2 Selección CPU/GPU

| Nivel | Mecanismo | Efecto |
|---|---|---|
| Compilación | `-DDMC_ENABLE_PGS=ON` | Compila Granite, paraLLEl-GS y las dos bibliotecas. `DMC_HAVE_PGS` solo en `dmc_overrides.cpp`: **0 fuentes generados recompilados** (65 pasos de ninja en PERF_012) |
| Compilación | OFF (por defecto) | Nada configurado; el árbol es el de `master` salvo el `#ifdef` |
| Ejecución | `DMC_GS_BACKEND=pgs` | Instala la GPU. Sin ella, `dmcStartPgsBackend` retorna al principio y no instala nada |
| Ejecución | `DMC_GS_ASYNC=1` a la vez | Incompatible: se registra un aviso y **no** se instala la GPU |

### 3.3 Inicialización de Vulkan

- **Inicio:** `dmcpgs::init` crea un contexto Granite (loader por volk; no hace falta el SDK de Vulkan) y un
  `GSInterface`.
- **Selección de GPU:**
  - sin `DMC_PGS_DEVICE`, Granite prefiere la discreta. En PERF_012 eligió la RTX 4060 y su nombre queda en el
    registro;
  - un índice fuera de rango **se ignora en silencio** (§5, pendiente 10).
- **Pipelines:** la precompilación se ejecuta en hilos al inicio. La caché del driver es **por ejecutable**: la primera
  corrida de cada exe nuevo compite con el juego (38 s en NVIDIA).

### 3.4 Registros GS

- **Privilegiados** (`PMODE`, `SMODE2`, `DISPFB1/2`, `DISPLAY1/2`, `BGCOLOR`): se leen de `GSRegisters`, que el juego
  escribe por el mapa de memoria y el checkpoint restaura.
- **`SMODE1`/`SRFSH`/`SYNCH1`/`SYNCH2`/`SYNCV`:** el runtime no los modela. Si valen 0 se usan los valores PAL
  entrelazados de los dumps de PCSX2 (documentado en el código).
- **CSR/SIGNAL/FINISH/LABEL:** por `SignalInterface`, con la semántica del frontend y sin espera. Hubo 0 en las escenas
  probadas.

### 3.5 Presentación

- **Ruta:** el hilo de la ventana llama a `Present()` del backend propio (`setRasterBackend`):
  1. `flush`;
  2. `vsync` (progresivo forzado, anti-blur, adaptado a la resolución horizontal interna);
  3. **lectura GPU→CPU síncrona** con `fence`;
  4. RGBA8 con alfa 255;
  5. reorganización de filas a 640 píxeles, el ancho fijo que espera `copyLatchedHostPresentationFrame`.
- **Prioridad:** la presentación tiene prioridad sobre el lock. El hilo del juego cede mientras hay una pendiente; sin
  esto, la presentación se paraba a los 4 frames.
- **Ticks:** los saltados se cuentan. `[PGS] stats` se registra cada 2 s.
- **CRTC:** el de paraLLEl-GS **sustituye** la presentación de los parches PCRTC 11/27 (§5, pendiente 11).

### 3.6 Importación inicial desde checkpoints

- **Cuándo:** con el primer paquete GIF.
- **Qué se importa:**
  - VRAM de 4 MiB (`getGSVRAM`);
  - registros recodificados desde `GS::getDebugSnapshot`.
- **HECHO:** los checkpoints `g002_O_office` y `g002_castle_entry` guardan registros de pantalla **limpios**. La
  contaminación vista en PERF_011 ocurría después de cargar, en el frontend CPU, y en modo GPU no se produce.
- **No reconstruible exactamente desde checkpoints existentes:**
  - se usan valores por defecto: PRMODECONT=1, PABE=0, FOGCOL=0, vértice en curso (RGBAQ/ST/UV/FOG);
  - PATH GIF inactivos. Esto es correcto en un punto `checkpointIdle`.

### 3.7 Respaldo al GS software

- **Si Vulkan falla al iniciar** (probado ocultando los drivers con `VK_DRIVER_FILES` apuntando a un ICD inexistente):
  - se registra «initialisation failed … software GS unchanged»;
  - el juego sigue con el GS CPU.
- **No hay respaldo a mitad de partida:** si la GPU falla después de instalarse, no se vuelve al GS CPU.

## 4. Rendimiento (PERF_012, HECHO)

**Condiciones:**
- **Equipo:** portátil con RTX 4060 Laptop (driver 621.01, Vulkan 1.4) e iGPU AMD.
- **Juego:** checkpoints `g002_O_office` y `g002_castle_entry`, con la configuración de PERF_005: 50 Hz forzados, deuda
  L50, alias IOP y ADMA. GS síncrono en las variantes CPU.
- **Medida:** fields/s cronometrados por el runtime. Dos rondas en orden alternado.
- **Variantes:**
  - `cpu_ref`: exe de referencia `bd0b2083`;
  - `cpu_new`: exe del prototipo sin GPU;
  - `gpu`: exe del prototipo con `DMC_GS_BACKEND=pgs`.

| fields/s (ronda 1 / ronda 2) | Oficina 16450–16990 | Castillo 26800–27600 | Castillo 27600–28090 |
|---|---|---|---|
| `cpu_ref` | 6,92 / 6,42 | 5,92 / 5,54 | 5,42 / 5,12 |
| `cpu_new` | 6,79 / 6,40 | 5,94 / 5,32 | 4,88 / 3,86 (excluida\*) |
| `gpu` | 6,58 (excluida\*\*) / **13,42** | **9,47 / 12,00** | **10,06 / 11,24** |

- **Resultados excluidos:**
  - **\*** carga externa de unos 5,6 núcleos; el hilo del juego no llegó a saturar su núcleo (93,6 %);
  - **\*\*** primera corrida del exe nuevo: caché de pipelines fría y 4 núcleos de carga externa.
- **Resumen:**
  - oficina: 6,7 → **13,4**;
  - castillo: 5,3–5,7 → **10,1–12,0**.
- **Nuevo cuello de botella (INFERENCIA sobre medidas):**
  - con GPU, el hilo del juego está saturado (99,0–99,7 %): 74–105 ms de anfitrión por field, de los que el **VU1
    son 52–78 ms**;
  - el GS ya no limita.
- **Coste del backend por field presentado:**
  - hilo del juego: envío GIF 1,8–2,1 ms; **espera del lock 4,4–7,0 ms** cuando cede a la presentación;
  - hilo de la ventana: 5,0–7,7 ms, de los que la **lectura GPU→CPU es 4,1–4,4 ms**.
- **Arnés frente a juego:**
  - el tiempo de GPU medido con marcas de tiempo es de unos **10,5 ms por field en la oficina y 9,3 en el castillo**,
    con 1 corrida por escena;
  - en el banco de PERF_011 eran **2,5–3,6 ms**;
  - causa UNKNOWN. **HIPÓTESIS:** bajada de reloj de la GPU con carga intermitente, o envíos más fragmentados.
- **Límites de estas cifras:**
  - dos escenas, un equipo y dos rondas;
  - sin comparación visual frame a frame dentro del juego, porque el ritmo difiere entre backends;
  - las medidas de una corrida con presentación congelada no son válidas.

## 5. Problemas pendientes

Severidad: **A** bloquea una integración definitiva; **M** necesaria antes de un uso general; **B** menor.

| # | Problema | Sev. | Estado | Evidencia | Siguiente acción |
|---|---|---|---|---|---|
| 1 | Congelación intermitente de la presentación: la ventana se para y el juego sigue | A | Abierto. Causa UNKNOWN. 1 de 9 corridas largas en PERF_012 (`r2_gpu_castle`, tick ≈27140). **Reproducido otra vez en la validación del commit** (oficina, tick ≈16420): el perro guardián indica que **dejó de llamarse a `Present`**, sin lock tomado (§8) | PERF_012 §6; §8 | Instrumentar el bucle de la ventana y el enganche `latchHostPresentationFrame` → `Present` para ver por qué deja de invocarse |
| 2 | Mutex único y lectura GPU→CPU síncrona | A | Mitigado (prioridad de la presentación), sin resolver | 4,1–4,4 ms de lectura + 4,4–7,0 ms de espera del juego por field | Lectura asíncrona en anillo; reducir el tiempo con el lock tomado |
| 3 | Perro guardián y ciclo de vida de hilos | M | Diagnóstico temporal | Hilo `detach` con bucle infinito y referencia al runtime; sin parada ordenada. Los hilos de precompilación de Granite tampoco se coordinan con el cierre | Hilo con parada explícita o retirarlo cuando se cierre el pendiente 1 |
| 4 | PATH recuperado por espejo de la estructura de `GifArbiter` | A | Funciona: 0 paquetes sin PATH en todas las corridas. Frágil ante cualquier cambio de vendor | `static_assert` de tamaño y validación por búsqueda; `ps2_runtime.cpp:673` descarta el PATH | Sustituirlo por el parche 43 si se autoriza |
| 5 | Parche 43 (pasar `pkt.pathId` al callback del árbitro, una línea) | A | **Propuesto, no aplicado, sin autorizar** | PERF_012 §2 | Revisión del usuario; después, parche documentado en `patches/` |
| 6 | Guardar y restaurar checkpoints en modo GPU | A | **No soportado** (el guardado usa `m_gsVRAM`, que deja de actualizarse) | Arnés aislado: idéntico en frontera de VSync (incluso con el PATH2 a mitad de etiqueta IMAGE); distinto a mitad de frame en la oficina (2 953 bytes) | Sección GS nueva, guardando solo en frontera de VSync. **Requiere autorizar el cambio de formato** |
| 7 | Estado GS no recuperable exactamente desde checkpoints antiguos | M | Documentado, con valores por defecto | §3.6 | Lo resuelve la sección GS del pendiente 6 para checkpoints nuevos. Los antiguos seguirán aproximados |
| 8 | Operaciones GS no soportadas en modo GPU: local→host, `ReadVram`/`WriteVram`, borrados HLE, dibujos de stubs | M | Contadas, no implementadas. Hubo 0 en las escenas probadas | `[PGS] stats` | Medir en menús, películas y cargas; implementar con `map_vram_read/write` lo que aparezca |
| 9 | Tiempo de GPU: unos 10 ms en el juego frente a unos 3 ms en el arnés | M | UNKNOWN | PERF_012 §5 | Perfilar la GPU (relojes, tamaño de los envíos) |
| 10 | `DMC_PGS_DEVICE` fuera de rango | B | Granite lo ignora en silencio y el registro muestra el índice pedido | PERF_012 §8 | Validar el índice y registrar el dispositivo efectivo |
| 11 | Menús, películas, cargas y CRTC (letterbox y paridad de campo frente a los parches 11/27) | M | Sin validar en modo GPU | — | Corridas dedicadas y comparación con PCSX2 |
| 12 | Fallo IMAGE del frontend CPU (subida partida en dos paquetes) | M | Abierto. **Independiente de Vulkan**: afecta a la ruta CPU de producción | PERF_011 | Fase propia: continuación de IMAGE entre paquetes en el frontend software |
| 13 | VU1 como nuevo límite (52–78 ms por field con GPU) | M | Abierto | PERF_005, PERF_008, PERF_012 | Siguientes pasos de PERF_006: OPMULA/OPMSUB/FMAND con cola MAC y reorganización A2. No iniciados |

**No resuelto en ningún caso:** ninguno de estos problemas se presenta como cerrado. PERF_012 solo verificó lo indicado
en la columna «Estado».

## 6. Reproducibilidad

### 6.1 Versiones fijadas

| Componente | Versión | Licencia |
|---|---|---|
| paraLLEl-GS (`Arntzen-Software/parallel-gs`) | `cc6184af7e0c03da603045ca371ffa5dae9b0655` | LGPL-3.0-or-later (`COPYING.LGPLv3`) |
| Granite (submódulo) | `16e7395f6a4858c1783dbf6f521f90b9d5f82ac5` | MIT |
| volk (submódulo de Granite) | `47cddf7ed97b94118a08aacb548a411188e016cc` | MIT |
| Vulkan-Headers (submódulo de Granite) | `11d6898377797e07dbd543aaaa367e4465074597` (v1.4.358) | Apache-2.0 / MIT |

- **Qué se versiona:** ningún código de terceros. CMake comprueba los commits de paraLLEl-GS y Granite al configurar;
  el script comprueba los cuatro.
- **Licencias:**
  - el proyecto es GPL-3.0-only y LGPL-3.0+ es compatible con ella;
  - paraLLEl-GS se enlaza **estáticamente**. **INFERENCIA, no asesoría legal:** quien distribuya un binario con
    paraLLEl-GS debe cumplir la LGPL (fuente o objetos que permitan reenlazar).
  - Hoy no se distribuye ningún binario (README, «Releases»).

### 6.2 Requisitos usados en PERF_012

- **Sistema y herramientas:**
  - Windows 11;
  - Visual Studio 2022 (MSVC 14.44, x64);
  - CMake 4.4.3 (el proyecto pide ≥ 3.21);
  - Ninja Multi-Config, el de Visual Studio;
  - Python 3.11;
  - Git.
- **Vulkan:** GPU y driver con Vulkan 1.3 o superior. Se probó con la RTX 4060 Laptop (driver 621.01, Vulkan 1.4.357);
  la iGPU AMD solo con el arnés de PERF_010. No hace falta el SDK de Vulkan.
- **No probado:** el generador de Visual Studio con `DMC_ENABLE_PGS=ON`.
- **Como en el resto del proyecto:**
  - código generado propio (`scripts/pipeline.py generate`, a partir del ELF del usuario);
  - vendor reconstruido con `scripts/pipeline.py bootstrap`;
  - opcionalmente, `recomp/vu1c` (`tools/vu1_replay/make_vu1c.py`).

### 6.3 Construir

```powershell
# 1. Dependencia exacta, fuera del árbol versionado (analysis/local/ está ignorado)
python scripts/fetch_parallel_gs.py analysis/local/ext/parallel-gs
#    (--verify comprueba un checkout existente sin red)

# 2. Configurar con la GPU (mismas opciones que el árbol de PERF_012, más las dos de PGS)
cmake -S . -B <build-dir> -G "Ninja Multi-Config" -DCMAKE_CONFIGURATION_TYPES=Release `
      -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl `
      -DDMC_GENERATED_DIR=<generated-dir> -DPS2X_ENABLE_FFMPEG=ON `
      -DDMC_ENABLE_PGS=ON -DDMC_PGS_SOURCE_DIR=<repo>/analysis/local/ext/parallel-gs

# 3. Compilar (desde un "x64 Native Tools Command Prompt for VS 2022")
cmake --build <build-dir> --config Release --target ps2EntryRunner
```

- **Árbol con los fuentes generados ya compilados:** activar la opción cuesta unos 65 pasos de ninja y ninguno
  generado.
- **Árbol nuevo:** compila además todo el código generado, como cualquier build desde cero (README, «Build»).
- **`/MD` frente a `/MT`:** paraLLEl-GS elige `/MT` si `CMAKE_MSVC_RUNTIME_LIBRARY` no está definido. El
  `CMakeLists.txt` fija `/MD` solo alrededor de su `add_subdirectory`. Un arnés aparte compilado contra la biblioteca
  necesita `/MT`.

### 6.4 Ejecutar en la oficina y el castillo

**Entorno de las corridas de PERF_012** (lo prepara `analysis/local/perf_005/tools/run_bench5.py`):

```powershell
$env:DMC_DEVSTATE_LOAD = "<ruta>\g002_O_office.dmck"   # o g002_castle_entry.dmck (checkpoints locales, no versionados)
$env:PS2X_CD_IMAGE = "<ruta a la ISO propia>"
$env:PS2X_RUNTIME_ARENA_BASE = "0x009FA000"; $env:PS2X_RUNTIME_ARENA_LIMIT = "0x00ABE000"
$env:DMC_P313_INIT_MODE = "ownership"; $env:DMC_P314_SYNC_REDECODE = "1"
$env:PS2X_VU1_NATIVE = "native"
$env:PS2X_SCHED_VBLANK_HZ = "50"; $env:PS2X_SCHED_MAX_HOST_LAG_MS = "50"
$env:PS2X_IOP_HEAP_ALIAS = "0x00020000:0x00080000"; $env:PS2X_SD_ADMA = "1"
$env:DMC_GS_BACKEND = "pgs"                             # quitarla = GS CPU
<build-dir>\bin\Release\dmc-recomp.exe original\SLES_503.58   # desde la raíz del repo, con las DLL del build en PATH
```

- **Registro esperado:** `[PGS] GPU GS installed: paraLLEl-GS on '<GPU>' …`. Después aparecen `[PGS] state imported …`
  y `[PGS] stats …` cada 2 s.
- **Primera corrida de un exe nuevo:** compila pipelines en frío. No usarla para medir.

**Opciones de diagnóstico:**

| Variable | Efecto |
|---|---|
| `DMC_PGS_DEVICE=<n>` | GPU por índice de Granite. Fuera de rango se ignora (pendiente 10) |
| `DMC_PGS_TIMESTAMPS=1` | Marcas de tiempo de GPU por etapa, en el registro de estadísticas |
| `DMC_PGS_DUMP_DIR=<dir>` | Vuelca frames presentados; `DMC_PGS_DUMP_EVERY` (25 por defecto) y `DMC_PGS_DUMP_MAX` (20) |
| — | El perro guardián `[PGS:watchdog]` siempre está activo en modo GPU (pendiente 3) |

### 6.5 Volver al backend CPU

- **En ejecución:** no definir `DMC_GS_BACKEND`, o darle otro valor. El exe con la GPU compilada se comporta entonces
  como la ruta CPU: fields/s iguales a la referencia dentro del ruido en PERF_012.
- **En compilación:** reconfigurar con `-DDMC_ENABLE_PGS=OFF`. Solo se recompila `dmc_overrides.cpp` y se reenlaza.

### 6.6 Comprobación de reproducibilidad (2026-12-07)

Ver el §8. Resumen: desde un **clon limpio de esta rama**, con vendor en `f03ffbde` y paraLLEl-GS descargado con el
script, se configuró con `DMC_ENABLE_PGS=ON` y se compilaron las bibliotecas del backend GPU sin usar nada de
`analysis/local/` salvo:
- los fuentes generados (`DMC_GENERATED_DIR`), que no pueden versionarse;
- la copia local de raylib que usa el árbol de pruebas sin red (`FETCHCONTENT_SOURCE_DIR_RAYLIB`).

**No se repitió el ejecutable completo desde cero:** obligaría a recompilar los fuentes generados, que se evita por
norma. El ejecutable completo con la GPU se compiló de forma incremental en el árbol de desarrollo.

## 7. Qué no está en Git y dónde está

| Material | Ubicación local | Motivo |
|---|---|---|
| Informes PERF_005–PERF_012 | `analysis/local/PERF_0*.md` | evidencia local; resumida aquí |
| Evidencias (dumps GS/GIF, VRAM, capturas, corridas, ejecutables, logs) | `analysis/local/perf_005` … `perf_012` (unos 5 GB en total) | material derivado del juego o voluminoso |
| Checkpoints de desarrollo | `analysis/local/perf004e/ckpt/*.dmck` | contienen memoria del juego |
| Clones de paraLLEl-GS y del arnés | `analysis/local/perf_010/ext`, `perf_010/harness` | código de terceros y experimental |
| Árbol de compilación de desarrollo | `analysis/local/p34int/build_ninja` | build |

## 8. Validaciones del commit de este hito

Resultado real de las comprobaciones previas al commit (2026-12-07). La evidencia está en
`analysis/local/perf_012/commit_validation/` (local).

| Comprobación | Resultado |
|---|---|
| `git diff --check`, incluidos los ficheros nuevos | sin errores |
| CMake con `DMC_ENABLE_PGS=ON` en el árbol de desarrollo | configura; verifica los commits de paraLLEl-GS y Granite |
| Compilación incremental ON | 2 pasos (`dmc_overrides.obj` y enlace; las bibliotecas de paraLLEl-GS ya estaban compiladas), **0 fuentes generados**. Exe `c176400e` |
| CMake con `DMC_ENABLE_PGS=OFF` y recompilación | 2 pasos, 0 generados; después `ninja -n` sin trabajo. El exe difiere de la referencia `bd0b2083` **solo en 6 bytes**, las dos marcas de tiempo de enlace del PE: código idéntico |
| Clon limpio de la rama + cambios del commit + vendor `f03ffbde` + paraLLEl-GS descargado con `fetch_parallel_gs.py` | descarga y verificación de los 4 commits correctas. Configuración ON correcta (15 s). Granite, paraLLEl-GS, `ps2_runtime`, `dmc_pgs_core` y `dmc_gs_pgs` compilados (156 pasos, 83 s, solo un aviso C4005 `NOMINMAX` redefinido). Exe completo no enlazado (§6.6) |
| Castillo con GPU (26640 → 27300, exe `c176400e`) | Imagen correcta: Dante y Trish ante el arco, 10 frames volcados. 0 `pathNotFound`, 0 `presentFail`, ningún aviso del perro guardián |
| Oficina con GPU (16387 → 16902, misma build, **primera corrida del exe**) | Primer frame correcto (puerta, lámpara). **La presentación se congeló en el tick ≈16420** y el juego siguió hasta 16902: **reproducción del pendiente 1** (ver abajo) |
| Ruta CPU (oficina, sin `DMC_GS_BACKEND`) | Llega al tick de parada; ninguna línea `[PGS]`; no se instala nada |
| Vendor | `f03ffbde`, limpio, 42 parches; **parche 43 no aplicado** |
| Procesos | ningún `dmc*` residual |

**Reproducción del pendiente 1 (HECHO, una corrida):**
- **Registro del perro guardián:** `no present call for 3 s while ticks advance (tick 16420, stage 0, gifTransfer holding
  lock=0 for 0 ms)`.
- **Lectura:** la presentación no estaba bloqueada dentro de `present()` (etapa 0) ni el lock estaba tomado. **Dejó de
  llamarse a `Present`.**
  - **INFERENCIA:** esto apunta a la hipótesis 2 (el bucle de la ventana o el enganche de presentación deja de invocar
    al backend) y en contra de un interbloqueo del mutex.
  - **Causa:** sigue siendo UNKNOWN.
- **Contexto:** era la primera corrida del exe nuevo, con la caché de pipelines fría (1,29 s de `gif_transfer` en la
  primera presentación).
- **Ritmo:** con la presentación parada, el juego pasó de unos 5 a unos 9,5 VSync/s.

## 9. Respaldo externo de las evidencias

`analysis/local/` no está en Git. Las instrucciones para PERF_007–011 están en
`analysis/local/perf_011/BACKUP_INSTRUCTIONS.md`.

**Para PERF_012**, copiar además:
- `analysis/local/PERF_012_GPU_RUNTIME.md`;
- de `analysis/local/perf_012/`: `diffs/`, `window/`, `frames/`, `perf/`, `save_restore/`, `parse_control/`,
  `tools/` y `build_logs/`. Los ejecutables (`exe/`) se pueden regenerar;
- `analysis/local/perf_010/harness/`: arnés y prueba de guardar y restaurar.

Ejemplo, ejecutado por el usuario:

```powershell
$src = "<repo>\analysis\local"; $dst = "<unidad externa>\dmc-recomp-evidence-2026-12-07"
robocopy "$src\perf_012" "$dst\perf_012" /E /XD exe
robocopy "$src\perf_010\harness" "$dst\perf_010\harness" /E
robocopy "$src" "$dst" PERF_012_GPU_RUNTIME.md
```

Los dumps, la VRAM y las capturas son material derivado de la ISO del usuario. **No deben subirse a GitHub** ni a
ningún sitio público.

## 10. Prioridades propuestas para PERF_013

1. Congelación de la presentación (pendiente 1). Ya se ha reproducido dos veces; la última indica que `Present` deja
   de llamarse.
2. Lectura asíncrona y reducción del lock (pendiente 2), que es además la mayor ganancia directa.
3. Decisión sobre el parche 43 (pendientes 4–5).
4. Checkpoints en modo GPU (pendiente 6), si se autoriza el formato.
5. Validación de menús, películas, cargas y CRTC (pendientes 8 y 11).
6. Tiempo de GPU en el juego (pendiente 9) y corrección de `DMC_PGS_DEVICE` (pendiente 10).

Fuera de la línea GPU, como fases propias: el fallo IMAGE del frontend CPU (12) y el VU1 (13).
