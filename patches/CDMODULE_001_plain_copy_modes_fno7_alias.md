# CDMODULE_001_plain_copy_modes_fno7_alias.patch — parche 44 (lecturas simples de CDMODULE según CdReadProc)

**Estado:** identificador histórico **44**, entrada 43 de `patches[]` en `upstream.lock.json` (el identificador 43
está reservado para un parche experimental que no forma parte de `master`). Nota permanente:
`analysis/notes/CDMODULE_001_ITEM_RESOURCE_LOADING.md`.

| Campo | Valor |
|---|---|
| Upstream | `14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7` |
| Base (parches 1–42) | `f03ffbde1ac5719c01baca2952b9fb2232a21db8` |
| `patched_commit` con este parche | `9864cbd978a9ebbf20f12a6c82ea56495a3fe929` (árbol `60b42ae43fcf45e4f7e75ac183562a84bf58a362`) |
| SHA-256 | `3cf0b3a99593a7501b60d88a1b160aacfbc32ad55663ecd944a2bb197d8e0537` |
| Archivos | 4 (+466/−22) |
| ELF | `SLES_503.58`, SHA-256 `d0753a6b…bab4`, CRC32 `77654AD2`, entry `0x00100008` |
| IRX | `CDMODULE.IRX`, SHA-256 `9d51f16d…34fa` |

## Problema

**Síntoma:** en los menús de estado de Devil May Cry (Item, Weapon, Map…) y en la ficha de un objeto recogido no se
cargan las texturas. La lista del inventario dibuja restos de otras texturas y no aparece la imagen grande del objeto.

**Causa:** el HLE del CDMODULE no reproducía tres comportamientos del IRX.
1. **`mode` sin `&2` ni `&8` rechazado.**
   - `CdReadProc@0x7E0` solo prueba `mode&2` (`0x848`) y `mode&8` (`0x8AC`, `0x924`, `0xAFC`). Con `mode` 0, 1 o 5
     hace la misma copia de tipo 0 al EE (`CdReadProcess@0xC48` fuerza `request[0x16]=0`).
   - El HLE solo aceptaba `mode==1`, y el EE usa `mode=0` en `CdFileRead` desde `Item_menu_init`, `Map_menu_init`,
     `Try_again_init`, `Result_00_init` y `Picture_fadein`.
2. **`fno=7` sin enrutar.**
   - La tabla de `cdfunc@0x1828` (`0x2798`) envía `fno` 2 y 7 a la misma entrada (`0x18B4`), es decir,
     `CdReadProcess(fno, request, 0)`, que ignora `fno`.
   - El EE usa `fno=7` en `CdItemRead@0x1CF000` (21 llamadas en el ELF). `CallCdModule@0x1CEC10` escribe
     `+2 = índice`, `+4 = LBA + índice × ceil(tamaño/0x800)`, `+8 = tamaño` y **`+0x14 = 5`**.
3. **`EE_TransSize` obsoleto.**
   - `CdReadProc` lo pone a 0 al empezar (`0x838`) y solo suma lo que transfiere esa lectura (`trans_mem_to_ee@0x6C0`).
   - El HLE conservaba el valor de la lectura anterior, y `fno=8` (`0x18CC`) lo devolvía.
   - El juego calcula con ese valor el siguiente destino (`Item_menu_init`: `P += CdGetEETransSize()`; el hueco de la
     imagen grande es ese `P`). Un valor obsoleto lleva la imagen a una dirección equivocada, dentro de `ITEM_ST1`.

## Cambio

**`module_factories.h`** — dos campos en `CdModuleBindings`, con valor por defecto 0, lo que mantiene el comportamiento
anterior:
- `uint8_t plainCopySelectBits`: si no es 0, una petición sin `&2` es una copia simple cuando
  `(mode & plainCopySelectBits) == 0`. `&8` sin `&2` sigue sin modelar y se rechaza.
- `uint32_t readAliasFunction`: otro `fno` que ejecuta la misma lectura que `readFunction`.

**`builtin_profiles.cpp`** — solo el perfil de DMC: `.plainCopySelectBits = 0x0A` y `.readAliasFunction = 7`.

**`cdmodule.cpp`:**
- `handleRpc` enruta `readAliasFunction` a `handleRead`.
- `handleRead`: una vez leídos los campos del request (petición bien formada), `EE_TransSize = 0` (`0x838`) antes de
  despachar.
  - Una lectura de tamaño 0, o una que el HLE rechaza después, informa 0 a un `fno=8` posterior.
  - Una petición mal formada (sin buffer de envío, demasiado corta o ilegible) no llega a ese punto y conserva el valor.
- Condición de copia simple según `plainCopySelectBits`. Sin el campo, se mantiene la comparación exacta con
  `supportedMode`.
- Los logs de lectura simple, de lectura por bloques y de rechazo indican el `fno` real (2 o 7).
- **No cambian:** `mode&2` / `mode&8` (`handleBlockRead`), SeReplace, películas, init, checkpoints (no se añade
  estado), las comprobaciones de límites ni el redondeo DMA a 16.
- **No hay** direcciones, recursos, LBA, índices ni tamaños del juego en la lógica.

**`ps2xTest/src/ps2_iop_tests.cpp`** — suite `DMC CDMODULE CdReadProc semantics (patch 44)`, con 15 tests:
- reutiliza `FakeIopHost`, una imagen sintética y 32 MiB de EE con centinela para detectar escrituras fuera de rango;
- incluye `../../ps2xIOP/src/module_factories.h` para el test de *bindings* por defecto, sin cambiar
  `ps2xTest/CMakeLists.txt`, que difiere entre las bases 42 y 43;
- cobertura:
  - `mode` 0/1/5;
  - alias `fno=7` y su log;
  - lecturas consecutivas en destinos adyacentes;
  - redondeo a 16;
  - tamaño cero;
  - rechazo con `EE_TransSize=0`;
  - petición mal formada que conserva `EE_TransSize`;
  - destinos y rangos inválidos;
  - `fno` 3, 5 y 6 sin atender;
  - *bindings* por defecto;
  - `mode=2` con bloques IOP/SPU;
  - `mode=0xA` (`TsndPortInit` y salto de la pareja con el bit de selección a cero);
  - bloques por el alias;
  - SeReplace.

## Validación

**Dónde se validó en el juego:** en compilaciones de pruebas con un parche adicional, el 43, que `master` no contiene; las
comparaciones de imagen, con GS por GPU (Vulkan) salvo donde se indica GS por CPU. Sobre la cadena de `master` se han
ejecutado las pruebas unitarias. La comprobación posterior en el juego con esa cadena y el GS por CPU se recoge en
`docs/KNOWN_ISSUES.md`, sección «Recent corrections».

- **Original (PCSX2, PINE)** — ver la nota permanente:
  - `fno=8 = 0x48C60` tras `ITEM_ST1.DAT`;
  - `ITEM_BIG.ITM[n]` en `0x912CB0` con `mode=5`;
  - `fno=8 = 0x57000` tras un `fno=7` (Weapon);
  - SHA-256 de los destinos en la RAM igual al de la ISO.
- **Reproducibilidad:** `scripts/pipeline.py apply_patchset()` sobre un clon nuevo de `14b1e5cb` reproduce el
  `patched_commit` de la tabla.
- **`ps2x_tests`:** compilados desde clones aislados con las opciones del árbol de referencia (generador Visual Studio):

  | Base | Sin el parche | Con el parche |
  |---|---|---|
  | `master` (42) | 564/572 | **579/587** |
  | Con el parche 43 (42 + 43) | 573/581 | **588/596** |

  - En ambas bases, mismas 8 fallas preexistentes y por nombre: 1 de CodeGenerator, 5 de PS2GS, 1 de
    PS2RuntimeExpansion (Error) y 1 de PS2RuntimeKernel. Las 8 son idénticas a las documentadas para 42 y 43.
  - Los 15 tests nuevos pasan en ambas bases.
  - Con el generador Ninja aparecen 2 fallas preexistentes más, en las dos bases y con y sin el parche: el corpus
    bilineal del GS y `PS2VU0MacFlags` (hashes de coma flotante sensibles a la generación de código).
- **En el juego** (compilación de pruebas, GS por GPU y por CPU):
  - **Inventario desde el checkpoint del castillo:** `ITEM_ST1` en `0x8CA050`; `fno=8 = 0x48C60`; `ITEM_BIG[12]` en
    `0x912CB0` con `mode=5`; la reapertura funciona.
  - **Arranque desde el ELF hasta el menú:** las 32 lecturas que no son de película son idénticas a las de la base, con
    6 películas PSS.

## Limitaciones

- `mode&8` sin `&2` sigue sin soporte (no se usa en el ELF): faltaría `TsndPortInit` en la ruta simple.
- Las RPC `NOWAIT` se completan de forma síncrona en el runtime: en el original, `recv` pasa de 1 al tamaño cuando el
  IOP termina; aquí queda el 1 que escribe `CallCdModule`. El juego obtiene el tamaño con `fno=8`, que es bloqueante.
  Es comportamiento general del runtime y este parche no lo cambia.
- Rutas con `fno=7`/`mode=0` no observadas en ejecución: guardado, fin de misión, resultados, *try again* y puntos
  débiles (mismo protocolo, HECHO estático).
- El defecto visual de los menús (texturas sin color o solo contorno; marcos azules en vez de grises) **no** lo
  resuelve este parche: los datos ya están exactos en la RAM. Queda para VISUAL_011.
