# PERF_012C — VU1 compilado: vía rápida exacta para los flags FMAC (E1a, opcional)

- **Fechas:**
  - investigación y experimento PERF_012C: 2026-12-07;
  - promoción a rama limpia desde `master`: 2026-12-13.
- **ELF:** `SLES_503.58` PAL, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`. Imagen de micro-memoria
  VU1 `a0dbee2aeac4dafa`.
- **Base:** `master` `1e947ad1` (PR #23), vendor `f03ffbde` (sin cambios).
- **Cambio:** solo el generador, `tools/vu1_replay/gen_vu1c.py` y `tools/vu1_replay/make_vu1c.py`. Nueva opción
  `--fast-flags`, **desactivada por defecto**. Sin ella la salida es idéntica byte a byte a la anterior.
- **No toca:** runtime, vendor, el intérprete, el despachador, el código EE generado, el GS (software ni paraLLEl-GS),
  el planificador, DMA, VIF ni checkpoints.
- **Evidencia local** (no versionada):
  - `analysis/local/PERF_012B_VU1_BUDGET.md` y `analysis/local/perf_012b/`: presupuesto del VU1;
  - `analysis/local/PERF_012C_VU1_FLAGS_E1.md` y `analysis/local/perf_012c/`: conteos, prueba de equivalencia,
    variantes E1a/E1b, verificación, benchmark y perfiles;
  - `analysis/local/perf_012c/promotion/`: generación, build, batería y verificación de esta rama.

- **Nombres:** E1a/E1b de PERF_012C no tienen relación con el experimento E1/E1a de PERF_003, que forzaba
  `__forceinline` en las ayudas FMAC y se descartó
  ([PERF_003_ARCHITECTURE_FEASIBILITY.md](PERF_003_ARCHITECTURE_FEASIBILITY.md) §10).

Clasificación: **HECHO**, **INFERENCIA**, **HIPÓTESIS**, **ESTIMACIÓN**, **UNKNOWN**.

## 1. Problema

**HECHO** (PERF_012B, perfil por muestreo y listado `/FAsc` del objeto VU1):
- Con el GS en GPU (rama experimental `experiment/gs-vulkan-spike`), el hilo del juego gasta por field 75,8 ms en la
  oficina y 87,7 ms en el castillo; de ellos, el VU1 se lleva 50,2 y 64,3 ms.
- El coste del VU1 es el mismo con el GS por CPU que con el GS en GPU: 2,0–2,4 M ciclos VU1 por field a 24–28 ns por
  ciclo.
- Dentro del código VU1 compilado, los flags suponen ≈51 %: `exactFlags`, `productSticky`, `macBits` y
  `FmacFlags::issue`, que no se integran en la función de 230 KB. `nrm` supone ≈13 %, las esperas ≈12 % y la
  aritmética FMAC ≈8 %.

Cada carril FMAC calcula el resultado `float` con redondeo hacia cero. Después evalúa el resultado exacto en
`long double` y llama a `exactFlags`, que devuelve Z/S/U/O y satura o vacía el valor. En MADD/MSUB llama además a
`productSticky` para el producto intermedio.

## 2. Oportunidad medida en el juego (HECHO)

La medida se hizo con instrumentación temporal sobre una copia del C++ generado, sin tocar el generador. En cada
resultado se comprobó que la vía rápida habría devuelto lo mismo.

| Por field | Oficina | Castillo |
|---|---|---|
| Instrucciones FMAC | 1,39 M | 1,64 M |
| Resultados FMAC (`exactFlags`) | 4,94 M | 5,93 M |
| Productos intermedios (`productSticky`) | 2,59 M | 3,28 M |
| **Resultados elegibles E1a** | **82,39 %** | **81,09 %** |
| **Productos elegibles E1a** | **82,05 %** | **81,49 %** |
| Violaciones de la condición en el juego | 0 | 0 |

- **Lo que no es elegible** son casi siempre **ceros exactos**: 380,9 M de 381,7 M rechazos por exponente en la
  oficina.
- Hubo **0 violaciones** en unos 7 000 M resultados y productos.
- **Underflow y overflow reales** (U/O) aparecen en menos del 0,02 % de los resultados.
- La cancelación que excluye la condición de MADD/MSUB solo se dio 112 veces.

**Lectores de MAC/status** (HECHO, micro-memoria completa reconstruida desde el ELF):
- hay 3 `FMAND` en `0x0740`, `0x2500` y `0x3110`, y 10 `FCAND`;
- ninguno es alcanzable desde las 17 entradas compiladas;
- **INFERENCIA:** `0x2500` está junto a las entradas interpretadas del castillo (`0x21c8`, `0x2668`, `0x26b0`), que
  heredan el MAC del estado que deja el código compilado.

**Corrección a PERF_012B:** allí se dijo que ningún microprograma lee MAC/status.
- **Lo que se sabía:** es cierto solo para el código alcanzable desde las entradas compiladas.
- **Lo que lo corrige:** la imagen completa sí contiene lectores.
- **Estado actualizado:** el MAC y el status deben seguir siendo **exactos**, así que eliminarlos queda descartado.

## 3. Condiciones y demostración (HECHO)

**Contexto del código generado:**
- los operandos pasan por `nrm`: son ±0 o normales finitos;
- la aritmética es `float` con `RoundingScope` (redondeo hacia cero), sin FTZ/DAZ y sin contracción FMA (`/fp:precise`;
  el listado muestra `mulss` y `addss` separados);
- e(x) es el exponente sesgado y RTZ el redondeo hacia cero.

**Cuándo se toma la vía rápida.** Solo donde está demostrado que no hay Z, U ni O, el valor no cambia y S es el signo
de `u`. Entonces los flags valen `(bits(u) >> 30) & 2`; en cualquier otro caso se ejecuta la llamada original sin
cambios.

| Caso | Condición |
|---|---|
| ADD/SUB/MUL (`u` = RTZ_f(m), exacto = RTZ_d(m)) | 1 ≤ e(u) ≤ 253 |
| MADD/MSUB (`u` = RTZ_f(acc ± p_f), p_f = RTZ_f(p), exacto = RTZ_d(acc ± p)) | 2 ≤ e(u) ≤ 253, 1 ≤ e(p_f) ≤ 253 y e(p_f) ≤ e(u) + 21 |
| Producto intermedio (pegajoso) | 1 ≤ e(p_f) ≤ 253 |

**(a) ADD/SUB/MUL.**
- Por el redondeo hacia cero, |u| ≤ |m| < |u| + ulp(u) ≤ 2¹²⁷ < `FLT_MAX`.
- Como RTZ_d es monótono y `u` es representable en `double`, `FLT_MIN` ≤ |u| ≤ |exacto| ≤ |m|.
- El signo de exacto es el de m, que es el de `u`, y exacto ≠ 0. ∎

**(b) MADD/MSUB.**
- **Error del producto:** p está en la misma binada que p_f, así que |p − p_f| < ulp(p_f) = 2^(e(p_f)−150) ≤
  2^(e(u)−129) ≤ |u|/4.
- **Error de la suma:** |(acc ± p_f) − u| < ulp(u) ≤ 2⁻²³|u|.
- **Cota:** |m − u| < |u|/2, luego el signo de m es el de `u` y |u|/2 < |m| < 1,5·|u|.
- **Sin underflow:** |m| > 2^(e(u)−128) ≥ 2⁻¹²⁶.
- **Sin overflow:** |m| < 1,5·2¹²⁷ < `FLT_MAX`. ∎

La cota de cancelación y la condición sobre p_f cubren el caso de un resultado final normal con un producto
intermedio fuera de rango.

**(c) Producto intermedio:** se razona como en (a). ∎

**Comprobación empírica** (`analysis/local/perf_012c/equiv/`): se contrastó contra las funciones `exactFlags` y
`productSticky` reales de `vu/ps2_vu1_native.h`, con `RoundingScope` y `nrm`.
- **Valores límite:** todos los pares y tríos de 372 valores. Cubren signos, mantisas extremas y los exponentes 0–4,
  23–25, 100–103, 124–130, 149–151, 229–231 y 250–255.
- **Aleatorios:** 50 M por operación, sesgados a los bordes y a la cancelación (acc = −p ± 2 ulp).
- **Resultado:** ≈556 M casos y **0 discrepancias**.

### Límites de la prueba de equivalencia

- **Supuestos de la demostración:** valen para el código generado actual, compilado con MSVC `/fp:precise`, sin FMA,
  sin FTZ/DAZ y con el redondeo que fija `RoundingScope`. Un cambio de compilador u opciones, de
  `vu/ps2_vu1_native.h` (`nrm`, `exactFlags`, `productSticky`, `RoundingScope`) o del generador exige repetir la
  batería y la verificación estricta.
- **Prueba empírica:** es exhaustiva solo sobre el conjunto de valores límite; el resto es muestreo aleatorio. La
  garantía general la da la demostración, no el muestreo.
- **Verificación en el juego:** cubre dos escenas (oficina y castillo). Menús, películas y otras zonas no se han
  verificado con E1a.
- **Las 3 `FMAND`:** no son alcanzables desde las entradas compiladas. La equivalencia de los flags garantiza que sigan
  leyendo valores correctos si se llega a ellas por el intérprete.

## 4. Implementación

Por carril FMAC, con `--fast-flags`:
1. `u` se calcula como antes;
2. se toman sus bits con `std::bit_cast`;
3. si la condición se cumple, flags = signo; si no, `exactFlags(u, exacto)` sin cambios;
4. en MADD/MSUB, el producto se recalcula con la misma operación `float` (`vs * right`). Ese valor alimenta la
   condición y el pegajoso del producto: `pok ? signo : productSticky(...)`.

**Sin cambios:** `macBits`, `FmacFlags::issue`, `nrm`, el pipeline, los ciclos, Q/P, XGKICK y la memoria.

**Variante descartada.** **E1b** añadía los ceros exactos como vía rápida: elegía el 99,97–99,997 % de los casos y era
exacta (0 divergencias). Aun así fue **más lenta que E1a**: VU1 43,5 / 55,8 ms frente a 37,7 / 49,4 ms por field, con
`.text` +61 % y 152 s de compilación.
- **HIPÓTESIS sin medir:** comprobar si un operando es cero cuesta en todos los carriles de MADD/MSUB y solo acelera
  el ≈18 % de casos que son ceros.
- **Estado:** queda fuera del código de producción. El experimento se conserva en `analysis/local/perf_012c/`.

## 5. Resultados de PERF_012C (rama experimental, GS en GPU)

**HECHO**, medias de las rondas 2 y 3. La ronda 1 se excluyó por carga externa del 30–66 % y CPU al 91–110 %.
- **Ejecutables:** compilados en el mismo árbol; solo cambia el objeto VU1.
- **Configuración:** 50 Hz, L50, alias y ADMA, sin perfilador.
- **Máquina:** Ryzen 7 7735HS.

| | Base | **E1a** |
|---|---|---|
| VU1 en la oficina (ms por field) | 47,86 | **37,72 (−10,1; −21 %)** |
| VU1 en el castillo (ms por field) | 60,96 | **49,40 (−11,6; −19 %)** |
| Fields/s en la oficina | 13,91 | **16,14 (×1,16)** |
| Fields/s en el castillo | 12,04 | **13,91 (×1,156)** |

- Los ciclos VU1 por field son iguales.
- 0 congelaciones, 0 ticks saltados.

**INFERENCIA:**
- El objeto VU1 compilado en esta rama tiene el mismo `.text` (`20058ee2…`) que el E1a medido. El ahorro en ms de VU1
  no depende del GS, porque el coste del VU1 es igual con el GS por CPU (PERF_012B).
- Los fields/s con el GS por software de `master` **no se han medido** con E1a; su ganancia relativa será menor,
  porque el GS por software ocupa más parte del hilo.

## 6. Requisito de compilación y coste

- **`/d2OptimizeHugeFunctions`:** el `CMakeLists.txt` raíz aplica esta opción en Release a `recomp/vu1c/*.cpp`
  (PERF_001); en esta rama consta en la regla de ninja del objeto VU1, junto a `/O2`.
- **Banco `tools/vu1_replay`:** **no** aplica esa opción.
  - **HECHO:** compilado así, E1a no mejora (504–507 ms frente a 497–507 ms de la base en `--native 1 --repeat 5`).
  - **HIPÓTESIS:** sin la opción, la función E1a, más grande, pierde optimizaciones.
  - **Consecuencia:** el banco sirve para comprobar la corrección, no para medir esta opción. Un build sin
    `/d2OptimizeHugeFunctions` podría no ganar nada.
- **Coste:**

  | | Base | E1a |
  |---|---|---|
  | `.text` del objeto VU1 | 236 499 B | 347 919 B (**+47 %**) |
  | Compilación del objeto | 45 s | 63–84 s |

## 7. Validación de la rama limpia (HECHO)

La rama `perf/vu1-fast-flags-e1` sale de `master` `1e947ad1`. Solo cambian el generador y la documentación; no hay
paraLLEl-GS en el árbol. La evidencia está en `analysis/local/perf_012c/promotion/`.

**Generación** (`make_vu1c.py`, dos veces cada una):

| Variante | SHA-256 de `vu1c_a0dbee2aeac4dafa.cpp` |
|---|---|
| Sin opción | `10a82da70361f5afb5e18ddb894eaec9238018aaaaa03902841597604ffadb1d`, idéntica al VU1 promovido |
| `--fast-flags` | `52a7c46b1a966978bffc2f2654fd55882ab66e3263aa34fa7f454b3b53e19ef7`, idéntica al E1a de PERF_012C |

**Build** (incremental en el árbol de desarrollo; 0 fuentes EE generados recompilados):

| Variante | Pasos | Objeto VU1 (`.text`) | Compilación | Exe |
|---|---|---|---|---|
| E1a | 3 (VU1, `dmc_overrides.cpp` por el cambio de rama, enlace) | 347 919 B, `20058ee2…`, igual al medido en PERF_012C | 63 s | `457e672f…` |
| Base (restaurado) | 2 | 236 499 B, `45b58e50…` | 41 s | `b4d41795…` |

- La regla de ninja del objeto VU1 incluye `/O2` y `/d2OptimizeHugeFunctions`.
- El exe base difiere de la referencia de `master` (`bd0b2083…`, PERF_008) solo en los 6 bytes de la marca de tiempo
  del enlace.

**Batería oficial** (`vu1_replay` compilado con la salida de cada variante):
- **Despachador T1–T9:** 0 fallos.
- **Terminación estricta:** sale con código 3.
- **Nativo + fuzz ×8:** 3 779 exactas y fuzz 26 620 exactas, 0 discrepancias.
- **Fuzz ×32:** 106 642 exactas, 0 discrepancias.
- **`cap_smoke`:** 901 exactas.
- **`cap_smoke_perturbed`:** 898 exactas y exactamente las 3 diferencias sembradas.
- **Comparación:** las seis salidas, sin los tiempos de host, son **idénticas** entre base y E1a y con las corridas de
  PERF_012C (`promotion/offline/compare.txt`).

**Verificación estricta en el juego** (`PS2X_VU1_NATIVE=verify`, `PS2X_VU1_VERIFY_STRICT=1`, GS por software, 50 Hz,
L50, alias y ADMA; exe `457e672f…`):

| Escena | Ticks | Comparadas | Divergencias | Omitidas | Rechazadas | Final |
|---|---|---|---|---|---|---|
| Oficina | 16387 → 17051 | 762 090 | 0 | 0 | 0 | tick de parada alcanzado, código 0 |
| Castillo | 26640 → 27600 | 835 691 | 0 | 0 | 0 | tick de parada alcanzado, código 0 |

`verify` compara llamada a llamada:
- todos los campos de `VU1State`: VF, VI, ACC, Q, P, I, R, MAC, status, clip, pipeline y bits de parada;
- la memoria de datos VU1;
- los paquetes PATH1;
- el delta de ciclos.

Las llamadas «sin programa» (800 en la oficina y 4 968 en el castillo) son las entradas interpretadas. Continúan el
estado que deja el código compilado.

## 8. Estado y siguientes pasos

- **Estado:** opción del generador **desactivada por defecto**. Activarla supone regenerar
  `recomp/vu1c` con `make_vu1c.py --fast-flags` y compilar en Release.
- **Para 30 fields/s** (ESTIMACIÓN de PERF_012C §8) aún habría que quitar otros 20–22 ms de VU1 en la oficina y
  34–35 ms en el castillo.
  - **E2** (`nrm`/`macBits` sin llamada) y **E3** (esperas estáticas) no bastan.
  - Haría falta vectorizar los carriles FMAC o ejecutar el VU1 en paralelo con el EE.
- **No iniciado:** E2, E3 y PERF_013.
