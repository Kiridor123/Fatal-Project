# Fatal Project — Static Recompilation Port (Windows x64 & Android 10+ ARM64)

[English](#english) | [Español](#español)

---

<a id="english"></a>
## English

Native static recompilation port for **Windows x64** and **Android 10+ 64-bit (`arm64-v8a`)**, optimized to run at **60 FPS** on modest hardware (Intel HD Graphics 620 / Vulkan 1.1+ mobile GPUs such as Mali-G52/G57).

> **Legal Notice:** This repository and its releases **do not include** any game ROMs, textures, audio, or copyrighted original assets. You must provide your own legally obtained copy of the original Xbox game.

### Supported / Detected Game Version

This build is specifically designed and verified for the following **Original Xbox** release:

| Field | Detected Value |
| :--- | :--- |
| **Game / Edition** | **Project Zero** — **Europe (PAL, Multi-5: `En, Fr, De, Es, It`)** |
| **Original Platform** | Original Xbox |
| **Title ID** | `0x4D530059` |
| **XDK Version** | `4928` |
| **Internal Executable** | `default.xbe` |
| **SHA-1 of `default.xbe`** | `901ea5f19dfd93e57bc9793b95fcda93a56e8b05` |
| **Recommended Image** | `Project Zero Europe` |
| **Supported Formats** | `.iso` (Redump partition `0x18300000`), `.xiso` (offset `0`), or extracted folder containing `default.xbe` |

> **Important:** The **NTSC-U (*Fatal Frame*, USA)** and **NTSC-J (*Zero*, Japan)** editions use a different `default.xbe` binary and are **not compatible** with this build.

### Key Features

- **Native 60 FPS** with true unstretched **Hor+ widescreen/fullscreen** (`4:3`, `16:9`, and `Fullscreen`) — native widescreen 3D projection + synced CPU frustum culling (no disappearing doors/objects at screen edges), edge-to-edge film grain & vignette filters, and full `16:9` / `Fullscreen` expansion for the Camera Obscura frame, Map dark vignette, Title Screen, Pause/Load/Save sliding fusuma doors, Album, Mode Select, and Game Over backgrounds.
- **Built-in English Subtitles (FMVs & Cutscenes)** on both PC and Android — automatically reconstructed at runtime from your own `Project Zero Europe` disc using the MIT-licensed XOR approach from [karas84/ProjectZeroUndub](https://github.com/karas84/ProjectZeroUndub) (toggleable in settings, enabled by default).
- **Bilingual UI (`English` / `Español`)** with automatic OS language detection and active GPU adapter display on both PC and Android.
- **Built-in Japanese Miku 3D Model toggle** (`Western` / `Japanese`) using the original `m000_mikuj` model already present in the Europe disc.
- **Virtual `mods/` folder** (PC & Android): drop loose files matching the disc layout (e.g. `mods/Media/msg/ig_msg_s.obj` for custom subtitles, FMVs, undub audio, or models) to override the ISO cleanly without modifying it — guest file table sizes are auto-patched at boot.
- **Internal resolutions:** `480p`, `640p`, `720p`, `1080p`, `1440p`, and `2160p` on both PC and Android.
- **Persistent disk shader cache** (Direct3D 11, Direct3D 12, PC Vulkan, Android Vulkan) + **persistent `VkPipelineCache`** to eliminate shader compilation stutters.
- **Custom HD/4K texture pack support** (recursive scan of `textures/` including `Media/` and subfolders) + offline texture extractor in `tools/asset-extractors/`.
- **Xbox Dashboard language selector** (`EN/FR/DE/ES/IT`) and full physical gamepad & keyboard remapping.
- **Lightweight Android UI:** Xbox touch controls (`A/B/X/Y`, `LB/RB`, `LT/RT`, `BACK/START`, D-Pad, left stick, right-half touch camera), touch layout position/scale editor, auto-hiding settings gear (`2s`/`5s`/`10s`), top-right toggle icon to show/hide touch controls, and borderless white `60 FPS / °C` HUD.

### Installation & Usage (GitHub Releases)

#### Windows x64 (`FatalProject-Windows-x64.zip`)
1. Extract `FatalProject-Windows-x64.zip` into any writable folder.
2. Run **`FatalProject.exe`** (standalone — no compilation or extra dependencies needed).
3. On first launch, select your compatible ROM (`.iso`, `.xiso`, or `default.xbe`); it will be moved beside `FatalProject.exe` and the game will start immediately.
4. Press **`F1`** in-game to open the settings menu.

**Folders created beside `FatalProject.exe`:**
- `config\` — `settings.toml`, `fatalproject.log`, `shader_cache_*.bin`, and `vk_pipeline_pc.cache`
- `saves\` — save data
- `textures\` — custom HD/4K textures (supports `Media\` and recursive subfolders)
- `textures extracted\` — extracted game textures
- `mods\` — loose file overrides (e.g. `mods\Media\...`) loaded before the ISO without modifying it

#### Android 10+ 64-bit (`FatalProject-Android-arm64.apk`)
1. Install `FatalProject-Android-arm64.apk` (requires **Android 10+ / API 29**, **64-bit `arm64-v8a`**, and **Vulkan 1.1+**).
2. Grant storage access to create `/storage/emulated/0/Fatal-Project/` (saves, settings, and ROM persist even if you uninstall the APK).
3. Select your compatible ROM when prompted (or copy it directly into `/storage/emulated/0/Fatal-Project/`).
4. Tap the gear icon for settings; use the top-right icon to toggle touch buttons when playing with a controller.

### Estimated Minimum Requirements

| Platform | Recommended Minimum (60 FPS) |
| :--- | :--- |
| **Windows PC** | Windows 10/11 64-bit, 2-core / 4-thread CPU (e.g. Intel Core i5-7200U), 8 GB RAM, Direct3D 11 / Vulkan 1.1 GPU (e.g. Intel HD Graphics 620) |
| **Android** | Android 10+ (64-bit `arm64-v8a`), mid-range SoC (e.g. Helio G85/G99, Snapdragon 680/720G or better), 4 GB RAM, Vulkan 1.1+ GPU (Mali-G52/G57, Adreno 610+) |

### Building from Source

- **Windows x64:** place your `default.xbe` inside `assets/` and run `tools\build-helpers\build_pc.bat` (requires Visual Studio 2022/2026 C++, CMake, Ninja, and Clang/LLVM).
- **Package Release (PC + Android):** run `tools\build-helpers\release_pc.bat`.
- **Android ARM64:** run `tools\build-helpers\build_android.bat` (requires Android SDK/NDK r27+, JDK 17, and Gradle).

### License & Third-Party Notices

- This project is released under the **MIT License** — see [LICENSE](LICENSE).
- Built upon **XboxXBE-Recomp** (MIT License, Copyright © 2026 TGP482), English subtitles patch derived from **ProjectZeroUndub** (MIT License, Copyright © 2022 karas84), and open-source libraries (`Dear ImGui`, `toml++`, `stb_image`, `SDL3`, `DirectX Shader Compiler`, `Vulkan-Headers`, `shaderc`, `Zydis`, `LLVM`). See [THIRD_PARTY.txt](THIRD_PARTY.txt) and [extern/xbox-xbe-recomp/THIRD_PARTY.txt](extern/xbox-xbe-recomp/THIRD_PARTY.txt) for complete license texts.
- Original game trademarks and copyrights belong to their respective owners. No copyrighted game data is distributed here.

---

<a id="español"></a>
## Español

Port nativo mediante recompilación estática para **Windows x64** y **Android 10+ de 64 bits (`arm64-v8a`)**, optimizado para correr a **60 FPS** en hardware modesto (Intel HD Graphics 620 / GPUs móviles Vulkan 1.1+ como Mali-G52/G57).

> **Aviso legal:** Este repositorio y sus releases **no incluyen** la ROM del juego, texturas, audios ni activos originales con derechos de autor. Debes aportar tu propia copia legal del disco original de Xbox.

### Versión del Juego Compatible (Detectada)

Esta compilación está diseñada y verificada específicamente para la siguiente versión de **Original Xbox**:

| Campo | Valor Detectado |
| :--- | :--- |
| **Juego / Edición** | **Project Zero** — **Europa (PAL, Multi-5: `En, Fr, De, Es, It`)** |
| **Plataforma original** | Original Xbox |
| **Title ID** | `0x4D530059` |
| **Versión XDK** | `4928` |
| **Ejecutable interno** | `default.xbe` |
| **SHA-1 de `default.xbe`** | `901ea5f19dfd93e57bc9793b95fcda93a56e8b05` |
| **Imagen recomendada** | `Project Zero Europe` |
| **Formatos aceptados** | `.iso` (partición Redump `0x18300000`), `.xiso` (offset `0`) o carpeta extraída con `default.xbe` |

> **Importante:** Las ediciones **NTSC-U (*Fatal Frame*, EE. UU.)** y **NTSC-J (*Zero*, Japón)** tienen un binario `default.xbe` distinto y **no son compatibles** con los offsets de esta versión.

### Características Principales

- **60 FPS reales** con soporte **Hor+ sin estiramiento** en `4:3`, `16:9` y `Pantalla Completa` — proyección 3D panorámica nativa con culling de CPU sincronizado (sin puertas ni objetos que desaparezcan en los bordes), filtros de grano/viñeta a pantalla completa, y expansión completa a `16:9` / `Pantalla Completa` para el marco de la Cámara Oscura, la viñeta oscura del Mapa, la Pantalla de Título, las puertas fusuma de Pausa/Cargar/Guardar, Álbum, Selector de Modo y Game Over.
- **Subtítulos en Inglés integrados (FMVs y escenas)** en PC y Android — reconstruidos automáticamente en tiempo de ejecución desde tu propia ISO de `Project Zero Europe` usando el método XOR (licencia MIT) de [karas84/ProjectZeroUndub](https://github.com/karas84/ProjectZeroUndub) (activados por defecto y configurables desde el menú).
- **Interfaz bilingüe (`English` / `Español`)** con detección automática del idioma del sistema y visualización de la GPU real activa en PC y Android.
- **Selector de modelo 3D de Miku (`Occidental` / `Japonés`)** usando el modelo original `m000_mikuj` ya incluido en el disco Europeo.
- **Carpeta virtual `mods/`** (PC y Android): coloca archivos sueltos con la misma estructura del disco (ej. `mods/Media/msg/...`, videos FMV, audio undub o modelos) para reemplazar los de la ISO sin modificarla, con ajuste automático de tamaños en la tabla del juego.
- **Resoluciones internas:** `480p`, `640p`, `720p`, `1080p`, `1440p` y `2160p` en PC y Android.
- **Caché persistente de shaders en disco** (Direct3D 11, Direct3D 12, Vulkan PC y Vulkan Android) + **`VkPipelineCache` persistente** para eliminar tirones al cambiar de zona.
- **Soporte de texturas HD/4K personalizadas** (lectura recursiva de `textures/` incluyendo `Media/` y subcarpetas) + extractor offline incluido en `tools/asset-extractors/`.
- **Selector de idioma Xbox Dashboard** (`EN/FR/DE/ES/IT`) y remapeo completo de mando y teclado.
- **Interfaz liviana dedicada en Android:** controles táctiles de Xbox (`A/B/X/Y`, `LB/RB`, `LT/RT`, `BACK/START`, D-Pad, stick izquierdo y mitad derecha táctil para cámara), editor de posición/tamaño, engranaje auto-ocultable (`2s`/`5s`/`10s`), botón rápido superior derecho para ocultar/mostrar controles táctiles y HUD minimalista `60 FPS / °C` sin borde.

### Instalación y Uso (GitHub Releases)

#### Windows x64 (`FatalProject-Windows-x64.zip`)
1. Descomprime `FatalProject-Windows-x64.zip` en cualquier carpeta con permisos de escritura.
2. Ejecuta **`FatalProject.exe`** (no requiere compilar ni instalar dependencias adicionales).
3. En el primer arranque aparecerá una ventana pidiendo tu ROM compatible (`.iso`, `.xiso` o `default.xbe`). Al seleccionarla, se moverá automáticamente junto a `FatalProject.exe` y el juego arrancará de inmediato.
4. Pulsa **`F1`** dentro del juego para abrir el menú de configuración.

**Carpetas creadas junto a `FatalProject.exe`:**
- `config\` — `settings.toml`, `fatalproject.log`, `shader_cache_*.bin` y `vk_pipeline_pc.cache`
- `saves\` — partidas guardadas
- `textures\` — texturas personalizadas HD/4K (soporta `Media\` y subcarpetas)
- `textures extracted\` — texturas extraídas del juego
- `mods\` — reemplazo virtual de archivos sueltos (ej. `mods\Media\...`) cargados antes que la ISO sin modificarla

#### Android 10+ 64 bits (`FatalProject-Android-arm64.apk`)
1. Instala `FatalProject-Android-arm64.apk` (requiere **Android 10+ / API 29**, CPU **`arm64-v8a`** y GPU **Vulkan 1.1+**).
2. Concede permiso de almacenamiento para crear la carpeta persistente `/storage/emulated/0/Fatal-Project/` (tus partidas, ajustes y ROM se conservan aunque desinstales el APK).
3. Selecciona tu ROM compatible cuando la app lo solicite (o cópiala directamente en `/storage/emulated/0/Fatal-Project/`).
4. Toca el ícono de engranaje para abrir las opciones; el ícono superior derecho oculta o reactiva los controles táctiles si juegas con mando.

### Requisitos Mínimos Estimados

| Plataforma | Mínimo Recomendado (60 FPS) |
| :--- | :--- |
| **PC Windows** | Windows 10/11 64-bit, CPU 2 núcleos / 4 hilos (ej. Intel Core i5-7200U), 8 GB RAM, GPU compatible con Direct3D 11 / Vulkan 1.1 (ej. Intel HD Graphics 620) |
| **Android** | Android 10+ (64 bits `arm64-v8a`), SoC gama media (ej. Helio G85/G99, Snapdragon 680/720G o superior), 4 GB RAM, GPU con Vulkan 1.1+ (Mali-G52/G57, Adreno 610+) |

### Estructura del Repositorio

```text
Fatal-Project/
├── LICENSE                       # Licencia MIT del proyecto
├── THIRD_PARTY.txt               # Licencias y créditos de librerías de terceros
├── CMakeLists.txt                # Configuración principal de compilación PC
├── CMakePresets.json             # Presets CMake/Ninja (salida en build/pc/)
├── config/game.toml              # Símbolos XDK 4928 y configuración del recompilador
├── docs/                         # Arquitectura, mapa de memoria, guía ChaiNNer y handoffs
├── extern/                       # Runtime XboxXBE-Recomp (con parches) y terceros (stb_image)
├── tools/
│   ├── asset-extractors/         # Extractor de texturas Xbox a PNG con hash exacto
│   ├── build-helpers/            # Scripts: build_pc.bat, release_pc.bat, build_android.bat
│   └── symbol-scripts/           # Utilidades de análisis de símbolos
├── src/
│   ├── recompiled/
│   │   ├── generated/            # Código C++20 generado localmente (ignorado en Git)
│   │   └── patches/              # Hooks y parches manuales del juego
│   ├── runtime/                  # Subsistemas aislados: graphics/, audio/, input/, os/
│   └── platform/                 # Adaptaciones por SO: desktop/ (Windows) y android/ (APK)
└── build/                        # Artefactos compilados y releases (ignorado en Git)
```

Documentación adicional: [docs/architecture.md](docs/architecture.md), [docs/memory-map.md](docs/memory-map.md) y [docs/upscaling-chainner.md](docs/upscaling-chainner.md).

### Compilar desde Código Fuente

- **PC Windows x64:** coloca tu `default.xbe` en `assets/` y ejecuta `tools\build-helpers\build_pc.bat` (requiere Visual Studio 2022/2026 C++, CMake, Ninja y Clang/LLVM).
- **Empaquetar Release PC + Android:** ejecuta `tools\build-helpers\release_pc.bat` (genera `build\release\FatalProject-Windows-x64.zip`).
- **Android ARM64:** ejecuta `tools\build-helpers\build_android.bat` (requiere Android SDK/NDK r27+, JDK 17 y Gradle).

### Licencias y Software de Terceros

- Este proyecto se distribuye bajo la **Licencia MIT** — consulta [LICENSE](LICENSE).
- Basado en **XboxXBE-Recomp** (Licencia MIT, Copyright © 2026 TGP482), parche de subtítulos en inglés derivado de **ProjectZeroUndub** (Licencia MIT, Copyright © 2022 karas84) y librerías de código abierto (`Dear ImGui`, `toml++`, `stb_image`, `SDL3`, `DirectX Shader Compiler`, `Vulkan-Headers`, `shaderc`, `Zydis`, `LLVM`). Consulta [THIRD_PARTY.txt](THIRD_PARTY.txt) y [extern/xbox-xbe-recomp/THIRD_PARTY.txt](extern/xbox-xbe-recomp/THIRD_PARTY.txt) para los textos completos.
- Todas las marcas comerciales y derechos de autor del juego original pertenecen a sus respectivos propietarios. Este repositorio no distribuye archivos con copyright del juego.
