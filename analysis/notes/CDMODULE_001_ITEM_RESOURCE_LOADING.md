# CDMODULE_001 — Lecturas de recursos de los menús de estado e imagen de objetos (parche 44)

Fechas: 2026-12-14 (PERF_014B, detección) a 2026-12-15 (CDMODULE_001, 001E y 001F). ELF `SLES_503.58`: SHA-256
`d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`. IRX `CDMODULE.IRX`: SHA-256 `9d51f16d…34fa`.

Etiquetas: **HECHO**, **INFERENCIA**, **HIPÓTESIS**, **UNKNOWN**.

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

## 1. Síntoma

En una partida desde el arranque (PERF_014B) se vio lo siguiente:
- la ficha del orbe amarillo salía sin imagen;
- el inventario tenía zonas negras y restos de otras texturas;
- el log mostraba:
  - `unsupported fno=2 mode=0 size=0x48c60`;
  - una RPC no atendida `sid=0x12345678 rpc=0x2`;
  - `fno=8 → 0x18a80`;
  - una RPC no atendida `rpc=0x7`.

## 2. Primera divergencia (HECHO)

**Qué pide el EE** (`Item_menu_init@0x3C43E0`, `s0 = 0x898550`):
- `CdFileRead(ITEM_ST1, P = [0x8A0E00] = 0x8CA050, mode 0)`;
- después `P += CdGetEETransSize()` (`fno=8`);
- guarda `P` como destino de la imagen grande (`[0x898678]`) y reserva `0x34000`;
- `Item_select`, `Item_get_init` e `Item_get_move` leen esa imagen con `CdItemRead` (`fno=7`).

**En el original (PCSX2, PINE, savestate y captura en vivo):**
- `ITEM_ST1.DAT` (`0x122`, `mode=0`, `0x48C60`) se carga en `0x8CA050`;
- `fno=8` devuelve `0x48C60`;
- la imagen grande va a `0x912CB0` con `mode=5`;
- el SHA-256 de la RAM coincide con el de la ISO.

**En el recomp sin el parche:**
- `mode=0` se rechaza;
- `fno=7` no se atiende;
- `fno=8` devuelve el `EE_TransSize` de la lectura anterior (`0x18A80` de `EM25.EMD`).

**Resultado:** la imagen grande se pide en `0x8E2AD0`, dentro del rango que debía ocupar `ITEM_ST1`. Con 0 tras un
checkpoint se pediría en `0x8CA050`.

## 3. Causa en el IRX (HECHO estático)

- **`cdfunc@0x1828`:** tabla `0x2798`; `fno` 2 y 7 van a `0x18B4`, es decir, `CdReadProcess(fno, req, 0)`. `fno` no se
  usa y `req[0x16] = 0` (`0xC48`).
- **`CdReadProc@0x7E0`:**
  - `EE_TransSize = 0` en `0x838`;
  - `request+0x14` se lee en `0x840`, `0x8A0`, `0x91C` y `0xAF4`, y solo se prueba `&2` y `&8`.
- **`trans_mem_to_ee@0x690`:** DMA de `round_up(trozo,16)` sumado a `EE_TransSize`; `CdReadProcess` lo devuelve en
  `0xC8C` y `fno=8` en `0x18CC`.
- **`CallCdModule@0x1CEAA0` (EE):** tabla `0x584D10`.
  - Para `fno=7`: `+2 = índice`, `+4 = LBA + índice × ceil(tamaño/0x800)`, `+8 = tamaño`, `+0x10 = tamaño`,
    **`+0x14 = 5`**.
  - No hay llamadas con `fno` 3, 5 ni 6.
- **Usos:**
  - `mode=0` en 6 llamadores: Item, Map, Try again ×2, Result y Picture_fadein;
  - `fno=7` en 21 llamadores: armas, objetos, guardado, fin de misión, resultados y puntos débiles.

## 4. Corrección (parche 44)

Ver `patches/CDMODULE_001_plain_copy_modes_fno7_alias.md`.

- **Bindings:** dos campos genéricos, `plainCopySelectBits` y `readAliasFunction`. El perfil de DMC los fija a `0x0A`
  y `7`; para cualquier otro perfil valen 0 y el comportamiento no cambia.
- **`handleRead`:** `EE_TransSize = 0` al empezar cada lectura bien formada.
- **Logs:** indican el `fno` real.
- **Sin** valores específicos de recursos, direcciones ni índices.

## 5. Validación (HECHO)

- **Partida manual, versión española** (compilación de pruebas con GS por GPU y el diagnóstico previo al parche, desde el
  ELF):
  - 62 lecturas, 45 verificadas byte a byte contra la ISO con una comprobación independiente;
  - `IT_ST1_S.DAT` (`0x40BA0`), así que la imagen grande va a `0x8CA050 + 0x40BA0 = 0x90ABF0`;
  - armas, mapa, archivo, acción, orbe, Amulet y Vital Star;
  - sin regresiones en la carga del castillo (`mode=0xA`, SeReplace, `mode=2`).
- **Original:** la misma secuencia en los menús Item, Weapon (`fno=8 = 0x57000` tras un `fno=7` → `0x921050`), Map,
  File y Action.
- **`ps2x_tests`:** 15 tests nuevos; ver el documento del parche para la comparación con la suite de referencia.
- **Reproducibilidad:** `patched_commit` `9864cbd9` reproducido por `apply_patchset()` desde un clon nuevo.

## 6. Correcciones registradas

| Afirmación | Corrección | Evidencia |
|---|---|---|
| PERF_014B: «`CallCdModule` solo escribe `+0x14` para `fno==2`; el `fno=7` hereda `mode=0`» | **Refutada:** para `fno==7` escribe `+0x14 = 5` (`0x1CEC54`). La conclusión no cambia: el IRX trata 5 igual que 0 y 1 | desensamblado de `CallCdModule`; `mode=5` en el original y en el recomp |
| CDMODULE_001E, prueba r2: «con `mode=0xA` y selección 0 se aplican los bloques de sonido de la ranura 0» | **Expectativa errónea:** con `&8` y el bit `0x80` de la ranura a cero, `CdReadProc` salta la pareja (`0x91C–0x9F4`). Se corrigió la prueba, no el código | falló igual en base y en experimental; r3/r4 correctos |
| Vigilante PINE: `dest_no_match_10s` como posible corrupción | **No es corrupción.** Hay dos causas: los menús reutilizan `0x8CA050`, y `Tim2LoadImage@0x16FF30` y `Tim2LoadClut@0x1701C0` reescriben `GsTex0` (`+0x18..+0x1F`) en la cabecera TIM2 cargada | 2 coincidencias exactas, ambas justo al terminar la carga; desensamblado de las funciones TIM2 |

## 7. Pendiente

- **VISUAL_011:** con los datos exactos en la RAM, el recomp dibuja mal los menús en CPU y en Vulkan:
  - la lista sale sin nombres ni iconos;
  - las imágenes grandes salen solo como contorno gris;
  - los marcos salen azules en vez de grises como en PCSX2.

  Hay que localizar la primera divergencia entre la cabecera TIM2 procesada en la RAM y el píxel final.
- **VISUAL_012:** iluminación excesiva de Dante frente a PCSX2 en el diálogo del despacho. Sin atribuir.
- **`recv` de las RPC `NOWAIT`:** en el original pasa de 1 a `EE_TransSize` al completarse de forma asíncrona; en el
  runtime queda en 1. Es comportamiento general de las RPC y no se ha cambiado.
- **Rutas no observadas en ejecución:** guardado, fin de misión, resultados, *try again* y puntos débiles.
