# VISUAL_011_gs_image_block_addresses.patch — parche 45 (direcciones de bloque de sceGsExecLoadImage/StoreImage)

**Estado:** identificador histórico **45**, entrada 44 de `patches[]` en `upstream.lock.json` (el identificador 43
está reservado para un parche experimental que no forma parte de `master`). Nota permanente:
`analysis/notes/VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md`.

| Campo | Valor |
|---|---|
| Upstream fijado | `14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7` |
| Base (parches 1–42 y 44) | `9864cbd978a9ebbf20f12a6c82ea56495a3fe929` |
| `patched_commit` con este parche | `3438c02e13b698c23d6efabe209a3fdcac9a5907` (árbol `a336a649ff7cbda757a89b3da4ad5a47ecf87541`) |
| SHA-256 | `385a29b8bfccb5ca805e1b2ec1388bf6fbe1f3beec0f89f46f5d64192af869c4` |
| Archivos | 2 (`Stubs/GS.cpp` +7/−2; `ps2xTest/src/ps2_gs_tests.cpp` +363) |
| ELF | `SLES_503.58`, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008` |

## Problema

**Síntoma (Devil May Cry):**
- menús de estado con marcos azules, sin nombres ni iconos, y la imagen grande del objeto solo con el contorno;
- logo CAPCOM del arranque en negro;
- pantalla de carga de la tarjeta de memoria con gris y negro, sin colores.

**Causa:** los stubs HLE `sceGsExecLoadImage` y `sceGsExecStoreImage` convertían la dirección con
`vram_addr * 2048 / 256`, es decir, ×8. Pero la dirección que pasa libgraph ya está en unidades de bloque (64 palabras,
256 bytes), las mismas de `BITBLTBUF.DBP/SBP`.

Por eso todas las subidas iban al bloque `(8·dbp) & 0x3FFF`. El juego dibuja con `TEX0.CBP = dbp`, de modo que el GS
leía en `CBP` ceros o la CLUT de otro recurso. Con alfa 0, la textura no se veía.

**Evidencia primaria (ELF):**
- `sceGsSetDefLoadImage@0x100CC0` guarda `dbp` sin escalar en `BITBLTBUF` (bits 32–45; `dsll32/dsra` de `(short)dbp`),
  dentro de un paquete GIF de 0x60 bytes;
- `sceGsExecLoadImage@0x100FE8` envía por DMA esa cabecera tal cual (`QWC=6`) y después la imagen;
- `sceGsSetDefStoreImage@0x100EA8` guarda `sbp` sin escalar en `BITBLTBUF.SBP` (bits 0–13), en una estructura de 0x70
  bytes con códigos VIF delante.

**Evidencia en el juego (VISUAL_011):**
- índices de la textura en VRAM = ISO, 160000/160000;
- CLUT completa en `8·CBP`, 256/256 entradas;
- CLUT en `CBP`: 0/256;
- el cambio diagnóstico de una línea («D1») corrige CPU y Vulkan.

## Cambio

En `ps2xRuntime/src/lib/Kernel/Stubs/GS.cpp`:

```diff
-        uint32_t dbp = (static_cast<uint32_t>(img.vram_addr) * 2048u) / 256u;
+        uint32_t dbp = static_cast<uint32_t>(img.vram_addr);
...
-        uint32_t sbp = (static_cast<uint32_t>(img.vram_addr) * 2048u) / 256u;
+        uint32_t sbp = static_cast<uint32_t>(img.vram_addr);
```

Cada línea lleva su comentario explicativo.

**Sin cambios:**
- las máscaras de 14 bits (`& 0x3FFF`) al construir `BITBLTBUF`;
- `SBW=1`/`SPSM` del paquete de subida y el formato privado de 12 bytes de `GsImageMem` (`SetDef*`→`Exec*`);
- rasterización, CLUT, swizzling, mezcla, test de alfa, `TEX0` y scheduler.

No contiene direcciones, recursos ni identificadores de DMC.

## Procedencia (upstream)

Es un backport mínimo de una parte de `ran-j/PS2Recomp` `ccc1655f4fe015b1615eb1a5d63e15acf6d69561` (PR #359, «Fix
boot hangs…»). Es un commit agregado, 7 commits por delante del fijado `14b1e5cb`, con 90 ficheros
(+14473/−877). La viñeta pertinente es: «Honor libgraph image packet layout and transfer packing in
sceGsExecLoadImage/StoreImage».

**Incorporado:** solo las dos líneas `dbp`/`sbp` (`GS.cpp`). Upstream deja el mismo comentario sobre la unidad de
bloque.

**No incorporado (decisión documentada):**
- **Formato `GsImageMem`.** Upstream lee y escribe `BITBLTBUF/TRXPOS/TRXREG` en el paquete de 0x60 bytes de libgraph
  (`readGsImage/writeGsImage(..., store)`, giftag en 0x00, `BITBLTBUF` en 0x10).
  - En DMC las dos mitades (`SetDef*` y `Exec*`) son stubs y ningún llamador toca la estructura entre ellas (HECHO:
    `Tim2LoadClut`, `Vram_clr`, `Color_edit_disp`), así que el formato privado es coherente.
  - Además, la estructura de **StoreImage** de esta libgraph mide 0x70 bytes, con VIF `NOP/MSKPATH3/FLUSHA/DIRECT 6`
    delante: `BITBLTBUF` está en 0x20, no en 0x10 como supone upstream. Adoptar su formato no sería más fiel para
    este ELF.
- **`bytesForPixels` de PSMT8H/4HL/4HH**, el resto de stubs de libgraph y los cambios de IPU, SPU2, raster, etc.: no
  intervienen en esta ruta.

**Al actualizar el vendor:** cuando el fijado pase a un upstream que contenga `ccc1655f`, este parche quedará
duplicado y se retirará. Las pruebas de este parche no dependen del formato de `GsImageMem`: llaman a los stubs
`SetDef*` y leen el GS, así que deberían seguir siendo válidas tras esa actualización.

## Pruebas (`ps2xTest/src/ps2_gs_tests.cpp`, 6 nuevas, prefijo `patch 45:`)

Usan datos sintéticos. Las direcciones esperadas salen del swizzle de referencia independiente del propio fichero
(`referenceAddrPSMCT32/PSMT8`). Los valores de registro se leen con `runtime.gs().getDebugSnapshot()`, es decir, lo
que el GS recibió: la dirección del paquete temporal depende del arena del runtime.

1. **LoadImage CT32 16×16** en los bloques 0x0020, 0x0800, 0x13B8 (5048, el caso del juego), 0x2A41 (no alineado) y
   0x3F00:
   - `BITBLTBUF.DBP/DBW/DPSM`;
   - VRAM completa igual a la imagen esperada (4 MB comparados);
   - el bloque `(8·dbp)&0x3FFF` intacto.
2. **LoadImage 8×2 en (8,2)** dentro del bloque 5048 tras una CLUT 16×16: el camino de 16 colores de `Tim2LoadClut`,
   con `DSAX/DSAY`; los vecinos se conservan.
3. **LoadImage PSMT8 32×16** en el bloque 2624.
4. **Campo DBP de 14 bits:**
   - 0x3FFF es el último bloque de la VRAM;
   - 0x4123 va al bloque 0x0123, porque `DBP` tiene 14 bits.
5. **StoreImage CT32 16×16** desde los mismos cinco bloques:
   - los datos se escriben directamente en la VRAM, con un señuelo en `(8·sbp)&0x3FFF`;
   - se comprueban la salida y `BITBLTBUF.SBP/SBW`;
   - la VRAM no se modifica.
6. **StoreImage 8×2 desde (8,2)**: `SSAX/SSAY`.

**Resultados:**
- Sobre el vendor anterior (sin el parche, solo con las pruebas) las 6 fallan.
- Con el parche pasan las 6, y la suite completa tiene exactamente las mismas fallas por nombre que la referencia del
  parche 44:
  - cadena de `master`, 42 + 44 + 45 (Ninja): 583/593 (10, como 42 + 44);
  - con el parche 43 añadido: Ninja 592/602 (10) y Visual Studio 594/602 (8), como sus referencias.
- La prueba previa «roundtrip» se mantiene. Ya fallaba en la referencia por leer el paquete en `guestHeapBase()`, que
  no es donde cae con el arena de prueba. No se oculta ni se deshabilita.

## Validación en el juego

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

**GS por CPU (captura `gs_replay`, `replay` IDENTICAL):**
- las 40 subidas HLE van a `DBP = CBP` (5048…5112);
- estrella: índices 160000/160000 y CLUT en `CBP` 256/256 iguales al TIM2;
- color y alfa recuperados en las 7 muestras trazadas.

**GS por GPU (Vulkan):**
- estrella, amuleto, nombres, iconos de la lista (Vital Star, Amulet, Yellow Orb, Blue Orb), marcos grises y pestañas, frente a
  PCSX2;
- logo CAPCOM y pantalla LOAD de la tarjeta de memoria corregidos;
- oficina idéntica píxel a píxel al exe anterior;
- vídeos PSS y CDMODULE sin cambios.

## Limitaciones

- `Vram_clr@0x171210` (16 subidas de 256 KB desde `Main_init`) ahora borra los 4 MB de VRAM. Con el ×8 solo limpiaba
  dos zonas de 256 KB, las de los bloques 0 y 0x2000 (HECHO estático). No se observó por separado.
- `Color_edit_disp` (único uso de StoreImage, editor de color de depuración llamado desde `Main_win_disp→CLUT_disp`)
  no se ha ejecutado.
- Las subidas CT24 del stub siguen contándose a 4 bytes por píxel. Es otra corrección de upstream, no tratada aquí;
  no se han observado subidas CT24 por esta ruta en DMC.
