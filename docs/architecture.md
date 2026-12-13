# Arquitectura del Proyecto — Fatal Project

Este documento define las capas del proyecto, los limites entre codigo generado, parches manuales, runtime y plataforma, y las reglas obligatorias para futuras sesiones (humanas o asistidas por IA).

## 1. Estructura de Carpetas

```text
Fatal-Project/
├── CMakeLists.txt                   # Entrada principal de compilacion PC (Windows x64)
├── CMakePresets.json                # Presets CMake/Ninja -> build/pc/<preset>
├── .gitignore                       # Ignora build/, assets/, extracted_textures/, extern/toolchains/, generated/
├── README.md                        # Guia rapida de compilacion y uso
├── config/
│   └── game.toml                    # Configuracion de simbolos XDK 4928 y particiones del recompilador
├── docs/
│   ├── architecture.md              # Este documento (arquitectura y reglas)
│   ├── memory-map.md                # Mapa de memoria Xbox, direcciones clave y overrides HLE
│   └── handoffs/                    # Registros cortos por sesion/bloque de trabajo
├── extern/
│   ├── xbox-xbe-recomp/             # SDK upstream XboxXBE-Recomp (runtime base, recompilador, layouts XDK)
│   ├── third-party/                 # Cabeceras/librerias de terceros (ej. stb_image.h)
│   └── toolchains/                  # Herramientas portables locales (LLVM, Android SDK/NDK/JDK/Gradle/shaderc)
├── tools/
│   ├── asset-extractors/            # extract_textures.py y Extraer_Texturas.bat
│   ├── build-helpers/               # Scripts de compilacion y ejecucion (PC y Android)
│   └── symbol-scripts/              # Scripts auxiliares de analisis de simbolos
├── src/
│   ├── recompiled/
│   │   ├── generated/               # Salida cruda de xbe_recomp (32 particiones C++20 + tablas)
│   │   └── patches/                 # Hooks y overrides manuales especificos del juego (hooks.cpp)
│   ├── runtime/
│   │   ├── graphics/                # Backend movil Vulkan 1.1+, spirv (shaderc), texturedumper (stb_image)
│   │   ├── audio/                   # Salida AAudio 48 kHz estereo/mono para Android
│   │   ├── input/                   # Capa tactil + mando fisico remapeable Android
│   │   └── os/                      # Memoria 4GB mmap/ASharedMemory, pthreads, disco POSIX, dispatch ELF, compat/
│   └── platform/
│       ├── desktop/                 # Integracion PC Windows (UI F1, settings, controles teclado/mando, texturas)
│       └── android/                 # Proyecto Gradle Android 10+ (API 29, arm64-v8a), MainActivity y UI movil
├── assets/                          # Archivos originales de Xbox propiedad del usuario (ignorado en Git)
├── extracted_textures/              # Texturas PNG extraidas con hash de 16 digitos (ignorado en Git)
└── build/                           # Todos los binarios, caches y APK generados (ignorado en Git)
    ├── pc/release/                  # FatalProject.exe + FatalProject.dll + deps
    └── android/                     # FatalProject-Android-arm64.apk
```

## 2. Separacion de Responsabilidades

* **Raiz limpia:** Solo configuracion base de compilacion (`CMakeLists.txt`, `CMakePresets.json`), control de Git y `README.md`. Prohibido dejar scripts `.bat`, `.py`, binarios `.apk`/`.exe` o imagenes de prueba en la raiz.
* **`src/recompiled/generated/`:** Codigo generado automaticamente por `xbe_recomp`. No editar a mano; cualquier ajuste permanente debe ir en `config/game.toml` o como override en `src/recompiled/patches/`.
* **`src/recompiled/patches/`:** Parches y hooks manuales (`X86_FUNC(sub_XXXXXXXX)`) que reemplazan rutinas puntuales del juego mediante simbolos fuertes sobre alias debiles.
* **`src/runtime/`:** Implementaciones de subsistemas (`graphics/`, `audio/`, `input/`, `os/`) aisladas por responsabilidad. Un cambio de audio o controles no toca el codigo recompilado ni el renderer.
* **`src/platform/`:** Ciclo de vida, ventanas, UI y configuracion especifica de cada sistema operativo (`desktop/` para Windows x64, `android/` para Android 10+ ARM64).
* **`extern/`:** Codigo externo/upstream y toolchains portables. Si se modifica un archivo dentro de `extern/xbox-xbe-recomp/`, debe quedar documentado en `docs/handoffs/` y aislado con guardas limpias (`#ifdef _WIN32` cuando corresponda).

## 3. Reglas para Trabajar con IA sin Desordenar el Proyecto

1. **Delimitar el alcance:** Cada tarea debe tocar solo la capa correspondiente (ej. `src/runtime/graphics/` o `src/recompiled/patches/`).
2. **Sin duplicados ni archivos sueltos en raiz:** Reutilizar utilidades existentes en `tools/` y `src/runtime/`; guardar scripts nuevos siempre en `tools/<categoria>/`.
3. **Nunca romper el build cruzado:** Cualquier cambio en `extern/xbox-xbe-recomp/` o `src/recompiled/patches/` debe compilar tanto en **PC Windows** (`tools/build-helpers/build_pc.bat`) como en **Android ARM64** (`tools/build-helpers/build_android.bat`).
4. **Registrar handoffs:** Al terminar un bloque relevante, añadir un registro breve en `docs/handoffs/YYYY-MM-DD-<tema>.md` con archivos modificados, decisiones tomadas y verificaciones ejecutadas.
5. **Aislar experimentos:** Archivos temporales o pruebas de diagnostico van fuera del repositorio o dentro de `build/` (nunca mezclados en `src/` ni en la raiz).
