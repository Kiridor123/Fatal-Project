# Fatal Project — Recompilación Estática (Windows x64 y Android 10+ ARM64)

Port nativo mediante recompilación estática para **Windows x64** y **Android 10+ de 64 bits (`arm64-v8a`)**, optimizado para correr a **60 FPS** en hardware modesto (Intel HD Graphics 620 / GPUs móviles Vulkan 1.1+ como Mali-G52/G57).

> **Aviso legal:** Este repositorio y sus releases **no incluyen** la ROM del juego, texturas, audios ni activos originales con derechos de autor. Debes aportar tu propia copia legal del disco original de Xbox.

---

## Versión del Juego Compatible (Detectada)

Esta compilación está diseñada y verificada específicamente para la siguiente versión de **Original Xbox**:

| Campo | Valor Detectado |
| :--- | :--- |
| **Juego / Edición** | **Project Zero** — **Europa (PAL, Multi-5: `En, Fr, De, Es, It`)** |
| **Plataforma original** | Original Xbox |
| **Title ID** | `0x4D530059` |
| **Versión XDK** | `4928` |
| **Ejecutable interno** | `default.xbe` |
| **SHA-1 de `default.xbe`** | `901ea5f19dfd93e57bc9793b95fcda93a56e8b05` |
| **Imagen recomendada** | `Project Zero (Europe) (En,Fr,De,Es,It).iso` (Redump ISO completo o `.xiso` recortado) |
| **Formatos aceptados** | `.iso` (partición Redump `0x18300000`), `.xiso` (offset `0`) o carpeta extraída con `default.xbe` |

> **Importante:** Las ediciones **NTSC-U (*Fatal Frame*, EE. UU.)** y **NTSC-J (*Zero*, Japón)** tienen un binario `default.xbe` distinto y **no son compatibles** con los offsets de esta versión.

---

## Características Principales

- **60 FPS reales** con soporte **Hor+ sin estiramiento** en `4:3`, `16:9` y `Pantalla Completa` (3D ampliado horizontalmente, filtros de grano/viñeta a pantalla completa y menús/HUD/Cámara Oscura sin deformación).
- **Resoluciones internas:** `480p`, `640p`, `720p`, `1080p`, `1440p` y `2160p` en PC y Android.
- **Caché persistente de shaders en disco** (Direct3D 11, Direct3D 12, Vulkan PC y Vulkan Android) + **`VkPipelineCache` persistente** para eliminar tirones al cambiar de zona.
- **Soporte de texturas HD/4K personalizadas** (lectura recursiva de `textures/` incluyendo `Media/` y subcarpetas) + extractor offline incluido en `tools/asset-extractors/`.
- **Selector de idioma Xbox Dashboard** (Español por defecto con subtítulos) y remapeo completo de mando y teclado.
- **Interfaz liviana dedicada en Android:** controles táctiles de Xbox (`A/B/X/Y`, `LB/RB`, `LT/RT`, `BACK/START`, D-Pad, stick izquierdo y mitad derecha táctil para cámara), editor de posición/tamaño, engranaje auto-ocultable (`2s`/`5s`/`10s`), botón rápido superior derecho para ocultar/mostrar controles táctiles y HUD minimalista `60 FPS / °C` sin borde.

---

## Instalación y Uso (GitHub Releases)

### Windows x64 (`FatalProject-Windows-x64.zip`)
1. Descomprime `FatalProject-Windows-x64.zip` en cualquier carpeta con permisos de escritura.
2. Ejecuta **`FatalProject.exe`** (no requiere compilar ni instalar dependencias adicionales).
3. En el primer arranque aparecerá una ventana pidiendo tu ROM compatible (`.iso`, `.xiso` o `default.xbe`). Al seleccionarla, se moverá automáticamente junto a `FatalProject.exe` y el juego arrancará de inmediato.
4. Pulsa **`F1`** dentro del juego para abrir el menú de configuración.

**Carpetas creadas junto a `FatalProject.exe`:**
- `config\` — `settings.toml`, `fatalproject.log`, `shader_cache_*.bin` y `vk_pipeline_pc.cache`
- `saves\` — partidas guardadas
- `textures\` — texturas personalizadas HD/4K (soporta `Media\` y subcarpetas)
- `textures extracted\` — texturas extraídas del juego

### Android 10+ 64 bits (`FatalProject-Android-arm64.apk`)
1. Instala `FatalProject-Android-arm64.apk` (requiere **Android 10+ / API 29**, CPU **`arm64-v8a`** y GPU **Vulkan 1.1+**).
2. Concede permiso de almacenamiento para crear la carpeta persistente `/storage/emulated/0/Fatal-Project/` (tus partidas, ajustes y ROM se conservan aunque desinstales el APK).
3. Selecciona tu ROM compatible (`.iso` / `.xiso`) cuando la app lo solicite (o cópiala directamente en `/storage/emulated/0/Fatal-Project/`).
4. Toca el ícono de engranaje para abrir las opciones; el ícono superior derecho oculta o reactiva los controles táctiles si juegas con mando.

---

## Requisitos Mínimos Estimados

| Plataforma | Mínimo Recomendado (60 FPS) |
| :--- | :--- |
| **PC Windows** | Windows 10/11 64-bit, CPU 2 núcleos / 4 hilos (ej. Intel Core i5-7200U), 8 GB RAM, GPU compatible con Direct3D 11 / Vulkan 1.1 (ej. Intel HD Graphics 620) |
| **Android** | Android 10+ (64 bits `arm64-v8a`), SoC gama media (ej. Helio G85/G99, Snapdragon 680/720G o superior), 4 GB RAM, GPU con Vulkan 1.1+ (Mali-G52/G57, Adreno 610+) |

---

## Estructura del Repositorio

```text
Fatal-Project/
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

---

## Compilar desde Código Fuente

- **PC Windows x64:** coloca tu `default.xbe` en `assets/` y ejecuta `tools\build-helpers\build_pc.bat` (requiere Visual Studio 2022/2026 C++, CMake, Ninja y Clang/LLVM).
- **Empaquetar Release PC + Android:** ejecuta `tools\build-helpers\release_pc.bat` (genera `build\release\FatalProject-Windows-x64.zip`).
- **Android ARM64:** ejecuta `tools\build-helpers\build_android.bat` (requiere Android SDK/NDK r27+, JDK 17 y Gradle).
