# VISUAL_011 / VISUAL_011B — Texturas con paleta sin color: dirección de bloque de sceGsExecLoadImage/StoreImage

ELF `SLES_503.58` (PAL), SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`.
Parche: **45**, `patches/VISUAL_011_gs_image_block_addresses.patch` (SHA-256 `385a29b8…`).

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

## Conclusión

PCSX2 y RECOMP coinciden hasta el contenido de la CLUT que el juego sube: índices en VRAM iguales a la ISO
(160000/160000) y CLUT subida igual al TIM2 (256/256).

**Primera divergencia:** el paquete GIF que genera el stub HLE `sceGsExecLoadImage`. libgraph pasa la dirección en
unidades de bloque (`BITBLTBUF.DBP`) y el stub la multiplicaba por 8. Así, `Tim2LoadClut` subía la CLUT a
`(8·CBP) & 0x3FFF` mientras dibujaba con `TEX0.CBP = CBP`, y el GS leía ceros u otra CLUT, con alfa 0.

## HECHO

- **Original (bytes del ELF):**
  - `sceGsSetDefLoadImage@0x100CC0` escribe `dbp` sin escalar en `BITBLTBUF` (bits 32–45) de un paquete de 0x60 bytes;
  - `sceGsExecLoadImage@0x100FE8` lo envía por DMA tal cual;
  - `sceGsSetDefStoreImage@0x100EA8` escribe `sbp` sin escalar en `BITBLTBUF.SBP` de una estructura de 0x70 bytes
    (VIF `NOP/MSKPATH3/FLUSHA/DIRECT 6` + paquete GIF).
- **Llamadores de los stubs:**
  - `Tim2LoadClut`: 2 subidas, la CLUT 16×16 y la de 16 colores 8×2 en `(8·(n&1), 2·(n>>1))`;
  - `Vram_clr`, desde `Main_init`: 16 × 256×256 CT32 en `dbp = 0, 0x400, …, 0x3C00`;
  - `Color_edit_disp`: StoreImage + LoadImage, editor de depuración desde `CLUT_disp`/`Main_win_disp`.
  - Ningún llamador toca la estructura entre `SetDef*` y `Exec*`.
- **Captura CPU (`gs_replay`, `replay` IDENTICAL):**
  - antes, las subidas HLE iban a 7616…8128 y la CLUT en `CBP` era 0/256;
  - con el diagnóstico D1 y con el parche 45, van a `DBP = CBP` (5048…5112) y la CLUT en `CBP` de la estrella es
    256/256 igual al TIM2;
  - color y alfa correctos en las muestras trazadas.
- **Vulkan, antes → después:**
  - inventario: marcos azules → grises; nombres e iconos ausentes → presentes; estrella y amuleto solo contorno →
    completos, como PCSX2;
  - logo CAPCOM del arranque: negro → visible;
  - pantalla LOAD de la tarjeta de memoria: gris y deformada → roja, completa.
- **Sin cambio:**
  - oficina (`g002_O_office`): 256 fotogramas idénticos píxel a píxel;
  - arranque hasta el aviso de la tarjeta y la selección de idioma: idéntico;
  - vídeos PSS: mismos contadores de log.

## Partida manual (2026-12-17; versión española, compilación de pruebas con GS por GPU)

- HECHO (grabación y log de la partida):
  - logo CAPCOM;
  - pestañas Objeto, Arma, Acción, Mapa y Archivo con texto e imágenes;
  - estrella vital y amuleto completos;
  - pantalla de recogida de una gema amarilla (`ITEM_BIG[4]`) completa, cuando en la partida anterior solo se
    veía el contorno.
- Lecturas del CDMODULE iguales en semántica a las del oráculo de 001E: `IT_ST1_S` → `0x8CA050`,
  `fno=8` `0x40BA0`, imágenes grandes → `0x90ABF0`.
- Sin regresiones atribuibles al parche: cadencia y coste de VU1 por fase iguales a la partida anterior, dentro
  del ruido.
- El fallback de scanout del arranque es un evento de temporización: también aparece sin el parche, en un A/B
  de 12 arranques.

## INFERENCIA

- Toda textura indexada que pase por `LoadImageTim2` → `Tim2LoadClut` estaba afectada: menús de estado, título,
  avisos, tarjeta, `Main_win_ctrl` y game over. Las de color directo no lo estaban: `Tim2LoadClut` retorna si
  `ClutType == 0`. Por eso el fondo del título se veía bien.
- Con el ×8, `Vram_clr` solo limpiaba dos zonas de 256 KB, las que empiezan en los bloques 0 y 0x2000. Ahora limpia
  los 4 MB.
- Las diferencias residuales entre ejecuciones en título, aviso y cinemáticas son de fase de animación o de muestreo
  temporal; se concentran en bordes en movimiento y zonas animadas.

## HIPÓTESIS (no comprobadas)

- El game over y `Main_win_ctrl` deberían corregirse igual. No se han ejecutado.
- `Color_edit_disp` es inalcanzable en la versión comercial.

## Hipótesis refutadas o descartadas durante VISUAL_011

**Descartadas como causa del inventario sin color:**
- carga de datos (CDMODULE, parche 44): los índices en VRAM son exactos;
- recompilación EE;
- swizzle CSM1/CSA;
- caché de CLUT (`CLD`): en `CBP` nunca estuvo la CLUT correcta;
- `TEXA`/`TFX`/`TCC`, test de alfa y mezcla;
- cambios experimentales de la compilación de pruebas (GS por GPU y VU1): el defecto está en el upstream fijado.

**Hipótesis previa (CDMODULE_001E):**
- se pensaba que el residuo visual podía deberse a la carga;
- la evidencia que lo refutó: carga exacta frente a la ISO y la CLUT encontrada en `8·CBP`.

## Correcciones metodológicas (VISUAL_011B)

**Primera versión de las pruebas:**
- leía el paquete temporal en `guestHeapBase()+16`;
- con el arena de prueba (`PS2X_RUNTIME_ARENA_BASE`) el paquete no está ahí; por eso la prueba «roundtrip» previa ya
  fallaba en la referencia;
- la versión definitiva lee los registros que recibió el GS (`getDebugSnapshot`);
- las comprobaciones de VRAM no cambiaron.

## Precedente upstream

- `ran-j/PS2Recomp` `ccc1655f` (PR #359) corrige `dbp`/`sbp` igual y además cambia el formato de `GsImageMem`.
- El parche 45 solo toma las dos líneas.
- Al actualizar el vendor a un upstream que contenga `ccc1655f`, el parche 45 debe retirarse.
