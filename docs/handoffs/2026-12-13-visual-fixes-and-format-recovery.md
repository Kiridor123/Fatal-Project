# Handoff — 2026-12-13: Hor+ Widescreen, Fixes Visuales (PC/Android), Stand-alone Prebuilt y Respaldo Pre-Formateo

## Cambios Clave Realizados (13 de diciembre de 2026)

1. **Botones tactiles `LB` / `RB` en Android (`src/platform/android/app/src/main/cpp/android_ui.cpp`):**
   * Renombradas las etiquetas visuales de `WHT` y `BLK` a `LB` y `RB` en los controles en pantalla y el editor tactil.

2. **Ejecutable PC listo para jugar sin compilar (`tools/build-helpers/release_pc.bat` + `extern/xbox-xbe-recomp/runtime/app/game_code.cpp`):**
   * `FatalProject.dll` se distribuye precompilada junto a `FatalProject.exe` en `build/release/FatalProject-Windows-x64/` y `build/release/FatalProject-Windows-x64.zip` (~12.6 MB). Al abrir `FatalProject.exe`, solo pide seleccionar la ROM (o la detecta junto al `.exe`), la mueve a la carpeta del ejecutable y arranca sin requerir LLVM/compilacion local.

3. **Relacion de aspecto `16:9` y `Pantalla Completa` en Hor+ real sin estiramiento (`extern/xbox-xbe-recomp/runtime/gpu/`):**
   * Implementado escalado Hor+ en `FillAspectScale` (`backend_common.h` / `backend_common.cpp`, pasando `zparams.w` a todos los shaders de vertice) para que el 3D amplie el campo de vision horizontal sin deformar personajes ni escenarios, y los elementos 2D (menus, pantalla de titulo, marco de la Camara Oscura, subtitulos y cinematicas) conserven su proporcion original.

4. **Fix de corte de color / filtro en bordes laterales Hor+ (PC y Android):**
   * Agregado `CoversFullScreen(const Assembled& a, GuestExtent size)` en `extern/xbox-xbe-recomp/runtime/gpu/backend_common.cpp`.
   * Los pases 2D a pantalla completa con mezcla activa y sin escritura de profundidad (`blend && !zwrite` — grano de pelicula y vineta/tinte oscuro de Project Zero) ahora se extienden 100% de borde a borde, eliminando la costura vertical de brillo/color en los margenes izquierdo y derecho en `16:9` y `Pantalla Completa`.

5. **Fix de texturas con rayas horizontales en PC Direct3D 11 (`d3d11.cpp`, `d3d12.cpp`, `vulkan.cpp`, `gpu_vulkan_android.cpp`):**
   * **Causa raiz:** El juego deja `MipLODBias` con valor `-NaN` (`0xFFFFFFFF`). En C++, `std::clamp(NaN, min, max)` devuelve `NaN`, lo que hacia fallar `ID3D11Device::CreateSamplerState()` con `E_INVALIDARG (0x80070057)` y caia al sampler por defecto de D3D11 (`CLAMP`), estirando en rayas horizontales las paredes con UVs repetidas (`U > 1.0`).
   * **Solucion:** Guardado con `std::isfinite(bias)` (respaldo a `0.0f`), acotado `MaxMipLevel` a `15u`, e inicializados `ComparisonFunc = NEVER` y `MaxAnisotropy = 1` en los 4 backends graficos.
   * **Verificacion:** Captura directa en Direct3D 11 en `r000_genkan` confirmo texturas de pared detalladas sin rayas y bordes laterales sin cortes; APK compilado e instalado por ADB en TECNO KJ5 (`1115755421004012`).

6. **Eliminacion de bajones de 60 -> 5 FPS (~1 s) y limpieza de cuellos de botella (PC y Android):**
   * **Cache persistente de shaders en disco (`ShaderCache` en `backend_common.h/.cpp`):** usado por D3D11 (`shader_cache_d3d11.bin`), D3D12 (`shader_cache_d3d12.bin`), Vulkan PC (`shader_cache_vk_pc.bin`) y Vulkan Android (`shader_cache_vk_android.bin`), con guardado incremental cada 120 frames y al salir.
   * **Compilacion SPIR-V 5x-10x mas rapida en Android (`spirv_android.cpp`):** cambiado `shaderc_optimization_level_performance` a `shaderc_optimization_level_zero` (el driver Vulkan de Mali/Adreno ya optimiza internamente al crear pipelines).
   * **`VkPipelineCache` persistente en disco (`gpu_vulkan_android.cpp`, `vulkan.cpp`, `vulkan_api.h`):** guardado atomico en `config/vk_pipeline_android.cache` y `config/vk_pipeline_pc.cache`.
   * **Decodificador BC1/BC2/BC3 directo al staging buffer (`gpu_vulkan_android.cpp`) y buffers reutilizables (`d3d11.cpp`):** elimina reservas de `std::vector` y copias `memcpy` por mipmap, y ajusta `ReleaseOldTextures()` en Android (`kTexturesKept = 512`, `kIdleFrames = 300`) para evitar presion de RAM con RGBA8 sin comprimir.
   * **Lectura termica de Android fuera del hilo de render (`main_android.cpp`):** descubre una sola zona termica CPU/SoC una vez y la consulta cada 2 s en un hilo en segundo plano (`PhoneTempC()` paso a ser un load atomico sin I/O).

---

## Estado de Artefactos en Disco `E:` (Listos y Protegidos ante Formateo de `C:`)

* **Repositorio fuente:** `E:\Project Zero\ProjectZeroRecomp`
* **Release Windows (con tu `.iso`, `saves/` y `config/settings.toml` intactos):** `E:\Project Zero\ProjectZeroRecomp\build\release\FatalProject-Windows-x64\`
* **Release Windows limpio para distribuir (sin ROM ni saves):** `E:\Project Zero\ProjectZeroRecomp\build\release\FatalProject-Windows-x64.zip`
* **Release Android 10+ ARM64:** `E:\Project Zero\ProjectZeroRecomp\build\release\FatalProject-Android-arm64.apk`
* **Respaldo completo del chat e imagenes:** `E:\Project Zero\Backup_Chat_FatalProject\historial_chat_completo.md` (y `raw\transcript_full.jsonl`)
* **Toolchains autocontenidos en `E:`:**
  * Android completo (JDK 17, SDK, NDK, Gradle y cache): `E:\Project Zero\ProjectZeroRecomp\extern\toolchains\android\`
  * LLVM (`clang.exe`, `lld-link.exe`): `E:\Project Zero\ProjectZeroRecomp\extern\toolchains\llvm\`

## Recuperacion tras Formatear Windows (`C:`)
* **Solo para jugar:** Ejecutar directamente `E:\Project Zero\ProjectZeroRecomp\build\release\FatalProject-Windows-x64\FatalProject.exe` (no requiere instalar dependencias).
* **Para volver a compilar Android:** Ejecutar `tools\build-helpers\build_android.bat` (todo el toolchain ya esta en `E:`).
* **Para volver a compilar PC:** Instalar Visual Studio Community (carga de trabajo *Desarrollo para el escritorio con C++* + CMake + Ninja) y ejecutar `tools\build-helpers\build_pc.bat`.
* **Pendiente opcional:** Subir a GitHub cuando el usuario lo indique (no se ha subido nada todavia).
