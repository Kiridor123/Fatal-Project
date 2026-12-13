# Handoff — 2026-12-12: Port PC Windows, Port Android 10+ ARM64, Texturas y Reorganizacion

## Resumen del Estado Actual
Proyecto completamente operativo, verificado y reorganizado en arquitectura modular limpia:
* **PC Windows x64:** Compila y ejecuta a 60.0 FPS nativos (optimizado para Skylake / Kaby Lake `i5-7200U` + Intel HD 620 con D3D11, mas D3D12 y Vulkan).
* **Android 10+ (API 29) 64 bits (`arm64-v8a`):** APK release firmado, verificado con `aapt2` y `apksigner`, compilado con NDK r27c + Vulkan 1.1+ (con decodificacion software BC1/BC2/BC3) + AAudio + `libshaderc.a`.
* **Texturas:** 4,329 texturas unicas extraidas con hash exacto en `extracted_textures/` y soporte de reemplazo personalizado en PC y Android.

## Cambios Clave Realizados
1. **Correcciones de juego y graficos (`extern/xbox-xbe-recomp/runtime/` y `src/recompiled/patches/hooks.cpp`):**
   * Fix de modelos 3D sin textura (`D3DDevice_SwitchTexture = 0x0EBD90` + `CDevice_PixelShader` + `UpdateProjectionViewportMatrix`).
   * Fix de cinematicas WMV en negro (`D3DBLEND_CONSTANTALPHA` / `INVCONSTANTALPHA` en D3D11, D3D12 y Vulkan).
   * Fix de cajas grises detras de dialogos (`D3DDevice_SetPalette` preservando paleta activa NV2A ante `NULL`).
   * Fix de idioma Xbox Dashboard (`XC_LANGUAGE`, Espanol = 5 por defecto con subtitulos activados).
   * Fix de crash en `Game Start` (`IDirectSound_AddRef` y `IDirectSoundBuffer_SetRolloffFactor` en `src/recompiled/patches/hooks.cpp`).
2. **Interfaz PC (`src/platform/desktop/game_info.cpp`, `extern/xbox-xbe-recomp/runtime/core/input.*`):**
   * Resoluciones: Nativa, 480p, 640p, 720p, 1080p, 1440p, 2160p.
   * Pestaña `Controles`: remapeo interactivo de mando fisico (sin Home) y teclado, persistido en `settings.toml`.
   * Pestaña `Texturas`: toggle de reemplazo personalizado, volcado PNG/DDS y accesos directos a carpetas.
3. **Port Android 10+ 64 bits (`src/platform/android/` + `src/runtime/{graphics,audio,input,os}/`):**
   * Runtime POSIX/Android completo: `memory_android.cpp` (4 GB `mmap` + `ASharedMemory`), `threads_android.cpp`, `disc_android.cpp`, `dispatch_android.cpp`, `boot_android.cpp`, `audio_android.cpp` (AAudio 48 kHz), `spirv_android.cpp` (`libshaderc.a`), `texturedumper_android.cpp` (`stb_image.h` + DDS), `gpu_vulkan_android.cpp` (Vulkan 1.1+ con fallback de RenderPass, Fences, DescriptorPool y decodificacion BC1/2/3).
   * UI movil liviana (`android_ui.cpp`): resoluciones 480p–2160p, controles tactiles de Xbox (todos excepto Home), editor de posicion/tamano tactil, remapeo de mando fisico, engranaje auto-ocultable (`2s`/`5s`/`10s`), icono superior derecho para ocultar/reactivar botones tactiles, HUD inferior izquierdo blanco sin borde (`60 FPS / 40 C`) y reemplazo de texturas.
4. **Extractor offline (`tools/asset-extractors/extract_textures.py`):**
   * Extrae todas las texturas `XPR0` (`.xp2`, `.pkx`, `.mdl`, `.xpr`, `.acs`, `.mpk`, `.xbx`, `.xph`) en PNG con el hash exacto de `gpu::texturedumper::Key()`.
5. **Reorganizacion limpia del repositorio:**
   * Separacion estricta en `src/recompiled/{generated,patches}`, `src/runtime/{graphics,audio,input,os}`, `src/platform/{desktop,android}`, `extern/`, `tools/`, `docs/` y `build/`.

## Comandos de Compilacion y Verificacion
* **PC Windows:** `tools\build-helpers\build_pc.bat` -> salida en `build\pc\release\FatalProject.exe`
* **Android 64-bit APK:** `tools\build-helpers\build_android.bat` -> salida en `build\android\FatalProject-Android-arm64.apk`
* **Extraer texturas:** `tools\asset-extractors\Extraer_Texturas.bat` -> salida en `build\pc\release\textures extracted\`

## Pendientes / Siguientes Pasos Opcionales
* Prueba en dispositivo fisico Android 10+ (carpeta persistente `/storage/emulated/0/Fatal-Project/`).
* Reescalado de texturas por el usuario para crear el pack HD/4K en `textures/Media/`.


## Release Packaging (GitHub-ready, local only)
- Renamed entire project, binaries, UI, Android package (`com.fatalproject.recomp`), library (`libFatalProject.so`), logs (`fatalproject.log`), and release packages to **Fatal Project**.
- Fixed `extern/xbox-xbe-recomp/runtime/app/game_code.cpp` (`CompileLog()` writes to `config/compile.log`).
- Updated `tools/build-helpers/release_pc.bat` to package `build/release/FatalProject-Windows-x64/`, `build/release/FatalProject-Windows-x64.zip`, and `build/release/FatalProject-Android-arm64.apk`.
- Updated `.gitignore` to ignore `*.iso`, `*.xiso`, `*.xbe`, `*.log`, `*.dmp`, `*.keystore`, `*.jks`, `/saves/`, `/textures/`, `/textures extracted/`.
- Not pushed to GitHub (pending user decision). Note: `extern/xbox-xbe-recomp/.git` exists locally; before initializing the root Git repo, decide whether to track it inline (remove nested `.git`) or fork it as a submodule so local runtime patches are included.


## Android Hardware Verification (TECNO KJ5, Mali-G52 MC2, Android 13 via ADB)
- Fixed portrait/vertical swapchain orientation in `src/runtime/graphics/gpu_vulkan_android.cpp`: set `ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR` (instead of `caps.currentTransform` which was `ROTATE_90`), and ignored `VK_SUBOPTIMAL_KHR` for `swap_stale_` so SurfaceFlinger handles rotation smoothly without per-frame swapchain recreation.
- Fixed glslang HLSL matrix column-swizzle bug (`OpFSub %v4float %int_3 %int_2`) in `extern/xbox-xbe-recomp/runtime/gpu/shaders.cpp` (`wvp._m03_m13_m23_m33 - wvp._m02_m12_m22_m32` -> explicit `float4(...)` and `1.#INF` -> `asfloat(0x7F800000)`).
- Removed unsupported `SetHlslFunctionality1(true)` in `src/runtime/graphics/spirv_android.cpp`.
- Disabled geometry shaders (`geometry_shader_ = false`) in `src/runtime/graphics/gpu_vulkan_android.cpp` to prevent Mali-G52 `cmpbe_v2_compile_multiple_shaders` SIGSEGV on `Topology::Points` (`gs=1`) after the opening cutscene; native `VK_PRIMITIVE_TOPOLOGY_POINT_LIST` renders cleanly.
- Verified live on TECNO KJ5 via ADB: horizontal 1612x720 landscape title screen (60 FPS) and post-cutscene 3D gameplay (51 FPS, full 3D textures/lighting, 0 crashes, 0 shader errors).


## UI Tabs, Aspect Ratios & Locked 60 FPS on TECNO KJ5 (Mali-G52 MC2)
- Fixed Android settings tab switching in `src/platform/android/app/src/main/cpp/android_ui.cpp`: added FIFO touch-event queue (`g_imgui_events` + `ImGuiMouseSource_TouchScreen`) so quick taps are never dropped between frames, replaced `BeginTabBar` with large touch-friendly tab buttons (`Graficos` / `Controles` / `Texturas`) inside a scrollable `BeginChild`, and fixed the opacity slider display (`%d%%`).
- Added Aspect Ratio setting (`4:3`, `16:9`, `Pantalla Completa`) persisted as `aspect_ratio` (`0..2`) across PC (`d3d11.cpp`, `d3d12.cpp`, `vulkan.cpp`, `settings.cpp`, `game_info.cpp`) and Android (`gpu_vulkan_android.cpp`, `main_android.cpp`, `android_ui.cpp`).
- Optimized Android Vulkan renderer for locked 60 FPS on Mali-G52 MC2 (TECNO KJ5):
  - Fixed `WaitValue()` / `ResetFrame()` fence pipelining bug (previously serialized every frame synchronously, capping gameplay to ~31 FPS).
  - Implemented `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC` with per-frame descriptor set caching, `VC` (3 KB) UBO upload deduplication, and redundant pipeline-bind skipping.
  - Added zero-bandwidth `LOAD_OP_CLEAR` swapchain pass (`UNDEFINED -> PRESENT_SRC_KHR`), combined full-target `LOAD_OP_CLEAR` in `Clear()`, disabled `robustBufferAccess` & `occlusionQueryPrecise`, preferred `VK_PRESENT_MODE_MAILBOX_KHR`, defaulted `aniso = 0`, and set default Android resolution to `640p` (`1138x640`).
  - Verified live on TECNO KJ5 via ADB: all 3 settings tabs switch on first tap, `Pantalla Completa` fills `1612x720` edge-to-edge, and post-cutscene 3D gameplay runs at locked **60.0 FPS** (`59.7–60.1 FPS`) even at 59°C.
