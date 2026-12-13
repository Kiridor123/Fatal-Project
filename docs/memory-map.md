# Mapa de Memoria y Simbolos Clave — Fatal Project (Xbox PAL/EU)

* **Titulo:** Fatal Project — Region Europa (PAL)
* **Title ID:** `0x4D530059`
* **XDK Build:** `4928`
* **Entry Point:** `0x000DFB38`
* **Rango de codigo recompilado:** `0x00011000` .. `0x0015A688` (5,182 funciones en 32 particiones)
* **Rango de imagen XBE:** `0x00010000` .. `0x003B66C0`
* **Kernel Thunk Table:** `0x0015A6A0`

## 1. Mapa de Espacio Virtual Guest (32 bits dentro de reserva host de 4 GB)

| Rango Guest VA | Uso | Implementacion PC (`memory.cpp`) | Implementacion Android (`memory_android.cpp`) |
| :--- | :--- | :--- | :--- |
| `0x00010000` – `0x003B66C0` | Imagen XBE cargada (`.text`, `.rdata`, `.data`, secciones XDK) | `VirtualAlloc(MEM_COMMIT)` | `mprotect(PROT_READ \| PROT_WRITE)` |
| `0x00400000` – `0x7FFFFFFF` | Memoria virtual dinamica de usuario (`NtAllocateVirtualMemory`) | `VirtualAlloc` por paginas 4 KB | `mprotect` / `madvise(MADV_DONTNEED)` |
| `0x80000000` – `0x83FFFFFF` | RAM fisica contigua Xbox (64 MB, vista normal) | `MapViewOfFileEx` (vista 1) | `ASharedMemory_create` + `mmap(MAP_SHARED\|MAP_FIXED)` |
| `0xF0000000` – `0xF3FFFFFF` | RAM fisica contigua Xbox (64 MB, vista Write-Combine) | `MapViewOfFileEx` (vista 2 al mismo respaldo) | `mmap(MAP_SHARED\|MAP_FIXED)` al mismo `fd` |
| `0xFD000000+` | Thunks sinteticos para callbacks host -> guest | `dispatch::HostThunk` | `dispatch::HostThunk` |
| `0xFE000000+` | Thunks sinteticos para exports del kernel Xbox (ordinales 1..399) | `dispatch::KernelThunkAddress` | `dispatch::KernelThunkAddress` |

## 2. Direcciones y Simbolos Criticos de Fatal Project

| Direccion VA | Simbolo / Funcion | Notas tecnicas y correcciones aplicadas |
| :--- | :--- | :--- |
| `0x000DFB38` | `X86EntryPoint` | Punto de entrada principal del XBE. |
| `0x000EBD90` | `D3DDevice_SwitchTexture` | Enlazado en `config/game.toml`; critico para enlazar texturas 3D de escenarios y personajes (Mafuyu/Miku/Mansion Himuro). |
| `0x000ECAD3` | `D3DDevice_SetPalette` | Comportamiento hardware XDK 4928/NV2A: `SetPalette(stage, NULL)` libera la referencia COM sin borrar la paleta activa de la GPU (evita cajas grises opacas detras de caracteres de dialogo). |
| `0x000F2980` | `CDevice_KickOff` | Envia pushbuffer y sincroniza estado NV2A. |
| `0x000EF4A0` | `D3DDevice_Swap` | Cadencia fija 1:1 a 60 Hz (`app::Pace()` bloquea a 60 FPS reales para evitar camara lenta o aceleracion en pantallas de 90/120 Hz). |
| `0x000D9330` | Logica de subtitulos en cinematicas | Lee `XC_LANGUAGE` del Dashboard Xbox: oculta subtitulos solo en ingles (`1`) / japones (`2`); los activa automaticamente en espanol (`5`), frances (`4`), aleman (`3`) e italiano (`6`). |
| `0x00104293` | `IDirectSound_AddRef` | Override en `src/recompiled/patches/hooks.cpp`: devuelve refcount `2` (evita crash al iniciar cinematicas WMV en `0x09C897`). |
| `0x00105A79` | `IDirectSoundBuffer_SetRolloffFactor` | Override en `src/recompiled/patches/hooks.cpp`: devuelve `S_OK` (evita desreferenciar `CMcpxBuffer` interno no inicializado en HLE). |

## 3. Formato de Hash de Texturas (PC y Android)

`gpu::texturedumper::Key()` calcula un hash de 64 bits (16 digitos hexadecimales) sobre:
1. `{d.format, d.width, d.height}` (12 bytes little-endian)
2. Bytes del nivel mip 0 en memoria guest (`LevelSize(d, 0)`)
3. Si `d.format == 0x0B` (`P8`), los 1,024 bytes de la paleta de 256 entradas (`palette.colours`)

Nombre estandar de reemplazo: `{ancho}x{alto}_{hash16}_{FORMATO}.png` (o `.dds`), reconocido recursivamente en `textures/replacement/`.
