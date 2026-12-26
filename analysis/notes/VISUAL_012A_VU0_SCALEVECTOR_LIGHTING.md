# VISUAL_012A / A1 / A2 — Sobreiluminación: escala de sceVu0ScaleVector

ELF `SLES_503.58` (PAL), SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`.
Parche: **46**, `patches/VISUAL_012A_vu0_scalevector_f12_scale.patch` (SHA-256 `36ccb532…`).

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

## Conclusión

PCSX2 y RECOMP coinciden en la escena hasta el vector de color que construye `Set_light_matrix`.

**Primera divergencia:** el stub HLE `sceVu0ScaleVector`. Cuando la intensidad de una luz (`f12`) vale exactamente 0,
el stub escalaba el color por el primer componente de `a2` (el color de otra luz, 0–255); libvu0 devuelve un vector
nulo. Luces que deberían aportar 0 aportaban su color ×40–×58 (o ×1).

## HECHO

- **Original (bytes del ELF):** `sceVu0ScaleVector@0x102D80` = `lqc2 vf4,0(a1); mfc1 t0,f12; qmtc2.ni t0,vf5;
  vmulx.xyzw vf6,vf4,vf5x; jr ra; sqc2 vf6,0(a0)`. No lee `a2`; escala `x, y, z, w`; lee el origen antes de escribir.
- **Llamadores de iluminación (15 de 171 `JAL`):** `Set_light_matrix` (6), `Set_light_matrix_p` (3),
  `Eff_md_set_light_matrix` (6). Escalan en su sitio el color de cada luz por `Get_light_str`, que vale
  `max(1 − d²·k, 0)`, 0,0 exacto fuera del radio. `a2` conserva el color de otra luz entre llamadas.
- **Efecto (oficina, diagnóstico A/B):** A/A 126/126 fotogramas idénticos; A/B 76/117 distintos, solo en objetos
  iluminados; primera divergencia en el tick 16 407 del checkpoint `g002_O_office`.
- **Original (PCSX2):** en la cinemática de la espada, B coincide con PCSX2 en cara, pelo y espada de Dante y en Trish
  (B/PCSX2 0,88–1,07 según la fuente; mismo orden de luces), A sale ×2–×17 y satura.
- **Parche definitivo:** idéntico píxel a píxel al diagnóstico B (oficina 331/331, castillo 248/248 en los mismos
  ticks); en el objeto solo cambia `sceVu0ScaleVector`.
- **Distribución en la partida manual (diagnóstico B, 491 075 llamadas):** 38 053 resultados cambiados, 36 982 en
  la oficina (35 680 de iluminación), 265 en PSS #3, 583 en el castillo (254 de iluminación) y 0 de iluminación en los
  menús. Fuera de la iluminación solo cambian `strip_draw_polyline` (≤ 1,6·10⁻³¹) y `Hokan_pl` (≤ 3,4·10⁻³⁸).

## INFERENCIA

- Los cambios bruscos y destellos de un fotograma que tenía A proceden de luces que cruzan su radio (`f12` alterna
  entre 0 y valores positivos).
- El efecto es igual en CPU y Vulkan: la divergencia nace en el EE, antes del GS.

## HIPÓTESIS / NO DEMOSTRADO

- El abrigo de Dante sale en B un 12–39 % más claro que en PCSX2 sobre valores casi negros (luma 3–13): causa no
  demostrada (compresión, gamma u otra rutina HLE de VU0).
- El fuego y los efectos aditivos divergen igual en A y en B (resplandor plano amarillo frente a llamas): fase
  independiente **VISUAL_013**, no relacionada con este parche.

## Corrección metodológica

- En VISUAL_012A1, los rectángulos de PCSX2 colocados a mano daban caras de B un 15–25 % más oscuras; con registro
  local por región la diferencia desaparece.
