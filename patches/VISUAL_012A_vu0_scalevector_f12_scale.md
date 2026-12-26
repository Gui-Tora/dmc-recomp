# VISUAL_012A_vu0_scalevector_f12_scale.patch — parche 46 (escala de sceVu0ScaleVector = f12)

**Estado:** identificador histórico **46**, entrada 45 de `patches[]` en `upstream.lock.json` (el identificador 43
está reservado para un parche experimental que no forma parte de `master`). Nota permanente:
`analysis/notes/VISUAL_012A_VU0_SCALEVECTOR_LIGHTING.md`.

| Campo | Valor |
|---|---|
| Upstream fijado | `14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7` |
| Base (parches 1–42, 44 y 45) | `3438c02e13b698c23d6efabe209a3fdcac9a5907` |
| `patched_commit` con este parche | `c0fe8e9ead8a6c9c6808abe121ad5e1177fe9725` (árbol `707c40ef9ae753e7f9cd0616333aaafca490178b`) |
| SHA-256 | `36ccb5326571d4391a61c87e6e1de88c33bb1111323ec071686f0ce09c080d59` |
| Archivos | 2 (`Stubs/VU.cpp` +5/−10; `ps2xTest/src/ps2_vu_tests.cpp` +116) |
| ELF | `SLES_503.58`, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008` |

## Problema

**Síntoma (Devil May Cry):** sobreiluminación de personajes y objetos con luces puntuales. En la cinemática de la
oficina, Dante con la espada y Trish delante del fuego tienen la cara y el pelo blancos y sin detalle, el abrigo rosa
saturado y la espada blanca; la puerta y la moto están iluminadas cuando en el original están a oscuras. Saltos y
destellos de un fotograma cuando una luz cruza su radio.

**Causa:** el stub HLE `sceVu0ScaleVector`, cuando la escala `f12` vale `±0.0`, tomaba los bits de `a2` como float y,
si también eran 0, `(float)a2`. `a2` no es un argumento de la función:
- libvu0 `sceVu0ScaleVector@0x102D80` del ELF: `lqc2 vf4,0(a1); mfc1 t0,f12; qmtc2.ni t0,vf5;
  vmulx.xyzw vf6,vf4,vf5x; jr ra; sqc2 vf6,0(a0)`. La escala es solo `f12`; con 0 el resultado es un vector nulo.
- `Set_light_matrix@0x167600` (y `Set_light_matrix_p`, `Eff_md_set_light_matrix`) escala en su sitio el color de
  cada luz por `Get_light_str@0x16D8E0`, que vale `max(1 − d²·k, 0)`: **0,0 exacto fuera del radio**. En ese momento
  `a2` conserva el color de otra luz (0–255).
- Resultado con el stub anterior: luces que deberían aportar 0 aportaban su color ×40–×58 (hasta 9674) o ×1.

## Cambio

- `sceVu0ScaleVector`: `const float scale = ctx ? ctx->f[12] : 0.0f;` y se eliminan las 8 líneas del fallback a
  `a2`. Nada más cambia: lectura de los 16 bytes de `a1` antes de escribir `a0` (los operandos con alias, `a0 == a1`,
  se escalan una sola vez, como `lqc2`/`sqc2`), las cuatro componentes `x, y, z, w` multiplicadas (como
  `vmulx.xyzw`) y el mismo retorno.
- Sin excepciones para DMC. No toca cabeceras ni código generado (las 168 llamadas directas del generado y el
  envoltorio `sceVu0ScaleVector_0x102d80` llaman a este stub).

## Procedencia (upstream)

- Backport del bloque de `sceVu0ScaleVector` de upstream `ccc1655f` (PR #359), que hace exactamente lo mismo
  (`libvu0 takes the scale from f12 only`). La línea de código es idéntica; el comentario es propio.
- **No** incorpora el resto de `VU.cpp` de `ccc1655f` (RotTransPers, Normalize, InnerProduct, NormalLightMatrix,
  CameraMatrix, ClipScreen) ni otros cambios de libvu0.
- El parche no aplica sobre `ccc1655f` ni sobre upstream `main` (`a25c97a4`), porque allí el cambio ya existe.
- **Retirada:** al actualizar el vendor a un upstream que contenga `ccc1655f`. Antes de retirarlo, comprobar que la
  prueba `ScaleVector_zero_scale_ignores_a2` de upstream y las 5 de este parche siguen pasando.

## Pruebas (`ps2xTest/src/ps2_vu_tests.cpp`, 5 nuevas)

| Prueba | Comprueba | Sin el parche |
|---|---|---|
| `ScaleVector_zero_scale_ignores_a2` | Caso de upstream: `f12 = 0`, `a2 = 1.0f` → vector nulo | Falla (devuelve la entrada) |
| `ScaleVector_zero_scale_light_colour_in_a2_in_place` | Caso de `Set_light_matrix`: color (40, 65, 60, 1) en su sitio (`a0 == a1`), `a2.x = 40.0f` | Falla (×40) |
| `ScaleVector_negative_zero_and_values_use_f12` | `f12 = −0.0f` da ceros con signo (`vmulx`); `f12 = −0.5f` escala las 4 componentes | Falla (usa `a2 = 255.0f`) |
| `ScaleVector_zero_scale_ignores_any_a2_bit_pattern` | `f12 = 0` con `a2` = colores, entero 128, puntero a la tabla de luces, basura, π y bits NaN → `+0.0f` en todas las componentes, destino escrito | Falla |
| `ScaleVector_scales_xyzw_by_f12_positive_negative_small_and_in_place` | Escalas ±2^k (incluidas ±2^−20, pequeñas) con `a2` no nulo: `w` también escalada (a diferencia de `ScaleVectorXYZ`), en su sitio una sola vez; productos exactos | Pasa (cobertura, no discrimina) |

Las escalas son potencias de dos para que los productos sean exactos y la prueba no dependa del redondeo. Ver
limitaciones.

## Validación

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

- Diagnóstico A/B y comparación con una grabación de PCSX2: con la escala de `f12` (B), caras, pelo, espada y Trish
  coinciden con PCSX2; con el stub anterior (A) salen ×2–×17.
- Partida manual con el diagnóstico B, sin regresiones observadas.
- `patched_commit` reproducido por `apply_patchset()` de `scripts/pipeline.py` y por un reproductor independiente.
- Suite completa, fallas comparadas por nombre con la referencia del parche 45: cadena de `master`, 42 + 44 + 45 + 46
  (Ninja), 588/598; con el parche 43 añadido, Ninja 597/607 y Visual Studio 599/607. **Las mismas** 10/10/8 fallas
  preexistentes. Con solo las pruebas y sin el parche, las 4 discriminantes fallan y la de cobertura pasa.
- Exe con el parche definitivo (compilación de pruebas aislada): en el objeto `VU.cpp.obj` solo cambia
  `sceVu0ScaleVector` respecto a la referencia (523/523 funciones, 1 distinta). Frente al diagnóstico B:
  oficina 331/331 y castillo 248/248 fotogramas idénticos píxel a píxel en los mismos ticks (Vulkan);
  CPU estable; menús, armas e inventario iguales.

## Limitaciones

- La multiplicación usa el `float` del host (IEEE, redondeo al más cercano, desnormales). El FMAC de la VU0 no es IEEE
  (sin NaN/Inf, desnormales a cero, redondeo distinto). Es la misma semántica general del resto de stubs de `VU.cpp` y
  de upstream; no se modifica aquí y las pruebas no la fijan.
- El stub sigue sin enmascarar los 4 bits bajos de `a0`/`a1` (`lqc2`/`sqc2` los ignoran) y sigue escribiendo `v0 = 0`
  (el original no toca `v0` y sí `t0` y `vf4–vf6`). Sin observación de efecto; igual que upstream.
- El fuego y los efectos aditivos (VISUAL_013) divergen igual con y sin este parche: no forman parte de él.
