# VISUAL_012B / B1 / B2 — Registro R de la VU0 (VRNEXT/VRINIT) y efectos de partículas

ELF `SLES_503.58` (PAL), SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008`.
Parche: **47**, `patches/VISUAL_012B_vu0_r_register_per_vu0.patch` (SHA-256 `e3939af7…`).
**Estado:** fases VISUAL_012B, B1 y B2 **cerradas**; VISUAL_013 **cerrada parcialmente** (abajo).

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

## Conclusión

PCSX2 y RECOMP coinciden hasta la primera llamada a `Rand_set*`.

**Primera divergencia:** el `vrnext.x vf5,R` traducido.
- **PCSX2 y la consola:** R avanza un paso del LFSR de 23 bits y se escribe en `vf5.x`.
- **RECOMP antes del parche:**
  - se avanzaba un xorshift inventado sin escribir `vf5.x`;
  - `Rand_set*` devolvía lo que hubiera en `vf5.x`, a menudo fuera de rango o no finito;
  - R era un valor por contexto EE.

Toda la aleatoriedad de DMC pasa por esas 5 funciones. Por eso faltaban o salían mal el fuego, el humo, las chispas, el
polvo de la puerta y otros efectos.

| Llamadas estáticas en el ELF | `JAL` |
|---|---|
| `Seed_set` | 2 |
| `Rand_set1_1` | 1 573 |
| `Rand_set0_1` | 443 |
| `Rand_set_sp1_1` | 2 329 |
| `Rand_set_sp0_1` | 719 |
| Total `Rand_set*` | 5 064 |
| Total con `Seed_set` | 5 066 (desde 1 597 funciones) |

## HECHO

- **ELF:**
  - 13 instrucciones de R, todas en `Seed_set@0x1A0220` (`vrinit R,vf5x`) y `Rand_set*` (`vrnext.x vf5,R`);
  - 0 `vrget`/`vrxor`, 0 `cfc2`/`ctc2` sobre R, 0 `vcallms`; el microcódigo capturado no usa R.
- **Consola (issue #439, SCPH-77001):**
  - `0x3FAD0015 → 0x3FDA002B`;
  - `vrnext` con `ft = vf0` avanza R;
  - `CFC2 R` = `VRGET`.
- **Kernel EE** (memoria de los savestates de PCSX2):
  - la rutina `0xE3D8` pone R a 0 (`0x3F800000`);
  - ninguna ruta lee ni guarda R en los cambios de hilo, así que hay un R por VU0, compartido.
- **Savestates de PCSX2:**
  - R = `0x3F800000` antes de `Game_init`;
  - R = `0x3F989375` (la semilla) justo después;
  - después, cientos de miles de pasos.
- **RECOMP con el parche 47:**
  - desde un checkpoint del menú principal (R en estado 0, como el original) y NEW GAME, `Seed_set` pasa R de
    `0x3F800000` a `0x3F989375` sin ninguna variable de entorno;
  - la primera llamada a `Rand_set*` da `0x3FB126EB`, el primer paso del LFSR.
- **Partida manual y comparación con una grabación de PCSX2** (compilación de pruebas con GS por GPU): con el R
  corregido coinciden con PCSX2:
  - el fuego de la explosión de la moto;
  - las llamas detrás de Trish: núcleo RGB (129, 56, 19) frente a (121, 42, 19) en PCSX2, frente a (254, 232, 74)
    con el R antiguo;
  - la desaparición del haz y el tinte naranjas;
  - el polvo y la apertura de la puerta del castillo.
- **Parche definitivo frente al diagnóstico de R global de esa partida:**
  - fotogramas idénticos píxel a píxel en la oficina (6 606/6 606, con el mismo R inicial) y en el castillo
    (4 956/4 956);
  - desde el menú principal, las 241 423 llamadas a `Seed_set`/`Rand_set*` hasta la puerta del castillo coinciden en
    tick, función, dirección de retorno, hilo, entrada y resultado.

## Fuentes y diferencias

| Fuente | Qué aporta |
|---|---|
| Hardware original (consola SCPH-77001, issue #439) | vectores del LFSR; `VRNEXT` con `ft = vf0` avanza R; `CFC2 R` devuelve el valor completo |
| PCSX2 2.8.2 | igual salvo dos casos: el intérprete no avanza R con `ft = vf0` y el JIT enmascara `CFC2 R` a 23 bits. Donde contradice al hardware, se sigue el hardware |
| Upstream (PR #469, abierta) | misma semántica por instrucción, con R por contexto EE y ayudantes en `ps2_runtime_macros.h` |
| Parche 47 | semántica del hardware; un R por VU0 (`m_vu0.state().r`); LFSR en línea; `CFC2` completo |

**Específico de DMC:** las 13 instrucciones de R del ELF, la semilla de `Game_init` y los efectos afectados.

## INFERENCIA

- Las demás funciones consumidoras (IA, daño, combate, objetos) reciben ahora valores en rango con la secuencia del
  original. No se ha validado su comportamiento en partida.
- **Específica de DMC:** los efectos se veían mal porque partículas generadas con valores degenerados se acumulaban de
  forma aditiva, no por la mezcla del GS. Se apoya en la métrica de VISUAL_013 y en la identidad B = C.

## VISUAL_013 — cierre parcial

**Resuelto** dentro del alcance probado (oficina, puerta y exterior del castillo, frente a PCSX2 y con el parche
idéntico píxel a píxel al diagnóstico):
- la explosión de la moto;
- el fuego detrás de Trish: núcleo, parte alta y pared derecha de la región de VISUAL_012A1 a ×1,0–1,3 de PCSX2,
  frente a ×2–×11 con el R antiguo;
- el haz naranja del suelo;
- el tinte naranja anómalo;
- el humo y las partículas comprobados (moto en la puerta, rayo, llamas del brazo, destello de sangre);
- la apertura y el polvo de la puerta del castillo.

**Relación causal (HECHO):** con el R corregido, y sin ningún otro cambio, estos efectos pasan a coincidir con PCSX2;
con el R antiguo divergen. Lo demuestran el diagnóstico A/B y el parche final = B.

**Pendiente:**
- otros efectos sin referencia original (la grabación de PCSX2 termina en la vista del castillo), como las antorchas o
  los efectos de armas;
- la IA, el comportamiento de los enemigos, el daño y el combate;
- los temblores de modelos y cámara;
- RotTransPers (VISUAL_012C).

## Limitaciones

- **Checkpoints anteriores al 47:**
  - guardaban R por contexto y su `m_vu0.r` es el punto fijo (estado 0); pueden carecer del estado aleatorio real de
    la ejecución original;
  - el parche avisa al cargarlos y no reconstruye ni sustituye R.
- **El estado 0 también es legítimo** antes de `Game_init` (por ejemplo, en el checkpoint del menú principal): el aviso
  no demuestra por sí solo que un checkpoint sea histórico o inválido.
- **Checkpoints nuevos:** conservan R en CORE.
- **Validación:** se usan checkpoints nuevos o derivados; una ejecución con semilla reconstruida se declara
  **derivada**.
- **Benchmarks:** las cifras anteriores y posteriores al 47 no son comparables en ventanas con efectos, y uno que parta
  de un checkpoint histórico tiene R constante hasta el siguiente `Seed_set`.
- Desde el ELF sin mando, el juego se queda en la pantalla de título/tarjeta. El canal de mando de pruebas (P311) no
  hizo avanzar esa pantalla; desde el arranque solo se verificó que R está en el estado 0 y que no hay operaciones
  sobre R hasta NEW GAME.
