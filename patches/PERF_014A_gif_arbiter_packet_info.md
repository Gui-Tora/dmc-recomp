# PERF_014A_gif_arbiter_packet_info.patch — parche 43 (identidad del paquete GIF del árbitro)

**Estado:** entrada 43 de `upstream.lock.json`. Informe: `analysis/local/PERF_014A_GIF_ARBITER_PATCH43.md`
(propuesta original «43a» en `analysis/local/PERF_013_GPU_STABILIZATION.md`).

| Campo | Valor |
|---|---|
| Commit base | `f03ffbde1ac5719c01baca2952b9fb2232a21db8` (42 parches) |
| `patched_commit` con 43 parches | `19fba0a167d0b4ddcaad30c4a553e2fd5453ae62` (árbol `e99701d2f4fccc5544dd82e40f9f93d1e8c5d938`) |
| SHA-256 | `8a55b8da852f8a35772a1c4e12176778d66f2efcf4dc95f42eedf116d95219b3` |
| Archivos | 5 (+412/−0) |
| Exe validado | `535ec058…` (R5c, backend GPU, build incremental desde `19fba0a1`) |

## Problema

- `GifArbiter::ProcessPacketFn` solo recibe `(data, size)`. `ps2_runtime.cpp` instala un callback que descarta el PATH,
  lo que es correcto para el GS software.
- El backend GPU experimental (`runtime/dmc_gs_pgs.cpp`, `DMC_GS_BACKEND=pgs`) necesita el PATH real de cada paquete,
  porque paraLLEl-GS mantiene el estado de los GIFtag por PATH.
- Hasta PERF_013R lo recuperaba con un espejo del layout privado de `GifArbiter` (`m_processFn`, `m_queue`):
  `static_assert` sobre `sizeof` y búsqueda del puntero de datos en la cola. Eso depende de miembros privados y de cómo
  itera `drain()`.

## Cambio

- `ps2xRuntime/include/runtime/gs/ps2_gif_arbiter_packet.h` (nuevo): `GifArbiterPacketInfo { pathId, path2DirectHl,
  path3Image }` y `bool gifArbiterCurrentPacket(GifArbiterPacketInfo&) noexcept`.
  - Solo lo incluye el código que lo necesita.
  - `ps2_gif_arbiter.h`, incluido por `ps2_runtime.h` y por tanto por todo el EE generado, **no cambia**, ni el layout
    de ninguna clase.
- `ps2xRuntime/src/lib/gs/ps2_gif_arbiter.cpp`: `drain()` publica un contexto por hilo (`thread_local`) alrededor de
  cada callback, con un ámbito RAII que:
  - copia el PATH y los flags *antes* del callback, porque un `submit()` anidado puede realojar la cola;
  - restaura el contexto anterior al salir, también al desenrollar por una excepción (drains anidados).
  `gifArbiterCurrentPacket()` devuelve `false` fuera de una entrega.
- **Lo que no cambia**: el comparador del `stable_sort`, el orden de entrega y los argumentos del callback.
- `ps2xTest`: `gif_arbiter_packet_tests.cpp` (9 tests, suite `GifArbiterPacketInfo`), registrado en `main.cpp` y en
  `ps2xTest/CMakeLists.txt`.

## Validación

- **Build del juego**: dry run del árbol `p34int/build_ninja` con solo el vendor cambiado:
  `ps2_gif_arbiter.cpp.obj`, `ps2_runtime.lib` y el enlace. Son 3 pasos y 0 fuentes generados.
- **Reproducibilidad**: `scripts/pipeline.py apply_patchset()` sobre un clon nuevo en `14b1e5cb` con los 43 parches
  reproduce `patched_commit` exactamente. El mismo reproductor da `f03ffbde` con 42 parches.
- **`ps2x_tests`**: 581 tests (572 + 9). Pasan 573, con las mismas 8 fallas que con 42 parches (mismos nombres y tipo:
  preexistentes). Los 9 nuevos pasan.
- **Mutaciones**: cada uno de los 7 defectos deliberados en el árbitro hace fallar al menos 2 tests:
  - PATH siempre 3;
  - PATH1/PATH2 intercambiados;
  - flag IMAGE perdido;
  - flag DIRECTHL perdido;
  - sin restauración tras un drain anidado;
  - sin limpieza tras la entrega;
  - consulta siempre activa.
- **En el juego**: tráfico GIF, imágenes y ruta del GS software comparados en el informe PERF_014A.

## Limitaciones

- El contexto solo existe durante el callback síncrono de `drain()` y en el mismo hilo. Un consumidor que difiera
  trabajo debe copiar la identidad.
- Comportamiento upstream que el parche no cambia: un `drain()` anidado del *mismo* árbitro dentro de su propio
  callback ordenaría y vaciaría la cola que recorre el bucle exterior. Ni DMC ni el backend GPU lo hacen.
- El comparador de `drain()` no es un orden débil estricto: P3 IMAGE < P2 DIRECTHL < P3 por prioridad, y P3 IMAGE ≡ P3.
  El orden resultante es el de `std::stable_sort` con ese comparador, sin cambios, y los tests lo reproducen con el
  mismo algoritmo.
