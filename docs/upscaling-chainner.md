# Guía de ChaiNNer en Linux (Ryzen 5 5600G + RX 570 4GB) para Fatal Project

Guía específica para tu PC Linux (**AMD Ryzen 5 5600G**, **16 GB RAM**, **Radeon RX 570 4 GB**) usando los tres modelos 2x que elegiste:
* **`2xLiveActionV1_Span`** (SPAN — fotos, grano cinematográfico y capturas realistas)
* **`2xAoMR_mosr`** (MoSR — entrenado específicamente con 13,847 texturas 3D de videojuegos)
* **`2x-AnimeSharpV2_MoSR_Sharp`** (MoSR Sharp — bordes ultra nítidos para fuentes, menús, HUD e iconos)

---

## 1. Instalación de ChaiNNer en Linux (y nota clave sobre tu RX 570 4 GB)

1. Descarga el **AppImage** (o `.deb` / `.rpm`) de ChaiNNer desde:
   `https://github.com/chaiNNer-org/chaiNNer/releases`
2. Si usas AppImage:
   ```bash
   chmod +x chaiNNer-*-linux-x64.AppImage
   ./chaiNNer-*-linux-x64.AppImage
   ```
3. Verifica que tu RX 570 tenga Vulkan activo con Mesa **RADV**:
   ```bash
   vulkaninfo --summary | grep -i deviceName
   ```
   *(Debes ver `AMD Radeon RX 570 Series (RADV POLARIS10)`).*
4. Abre el **Dependency Manager** (icono de llave/engranaje arriba a la derecha en ChaiNNer) e instala:
   * **PyTorch** (selecciona versión **CPU** — *importante:* AMD ROCm oficial ya no soporta Polaris/RX 570 `gfx803`, así que instala PyTorch CPU para cargar/convertir modelos `.pth`/`.safetensors`).
   * **NCNN** (usa **Vulkan / RADV** directamente en tu **RX 570 4 GB**!).
   * **ONNX** (opcional, útil como puente `PyTorch → ONNX → NCNN` o inferencia rápida en CPU).

---

## 2. Cómo "Instalar" y Usar los Modelos en ChaiNNer

En ChaiNNer **no hay que instalar los modelos en una carpeta del sistema**: simplemente guarda los archivos descargados (`.pth` o `.safetensors`, y si trajeran versión `.param`/`.bin` de NCNN, también) en una carpeta tuya, por ejemplo:
```bash
~/ModelosIA/
├── 2xLiveActionV1_Span.pth
├── 2xAoMR_mosr.pth
└── 2x-AnimeSharpV2_MoSR_Sharp.pth
```
Luego, dentro de ChaiNNer, los cargas directamente seleccionando el archivo en el nodo **Load Model**.

### ¿Cómo acelerarlos en tu RX 570 4 GB (Vulkan / NCNN) vs Ryzen 5 5600G (CPU)?
* **Opción A — GPU RX 570 4 GB vía NCNN (Vulkan) [la más rápida si convierte]:**
  1. Primero crea un flujo corto de conversión una sola vez:
     `[PyTorch → Load Model]` → `[PyTorch → Convert to ONNX]` → `[ONNX → Convert to NCNN]` → `[NCNN → Save Model]` (genera `.param` + `.bin`).
  2. Luego usa `[NCNN → Load Model]` + `[NCNN → Upscale Image]` (en Ajustes de ChaiNNer → NCNN → selecciona tu **Radeon RX 570** y `Tile Size = 256` para no pasar de 4 GB VRAM).
  3. **Nota técnica:** `SPAN` y `MoSR` usan capas modernas que a veces **NCNN no soporta al convertir**. Si el nodo de conversión lanza error de operador no soportado, pasa directamente a la **Opción B**.
* **Opción B — PyTorch CPU / ONNX CPU en tu Ryzen 5 5600G (100% compatible con SPAN y MoSR):**
  * Usa directamente `[PyTorch → Load Model]` + `[PyTorch → Upscale Image]` (con Spandrel integrado en ChaiNNer, **tanto `SPAN` como `MoSR` funcionan al 100% sin fallos**).
  * Las texturas de Xbox son pequeñas (`64×64` a `256×256`), y un **Ryzen 5 5600G (6 núcleos / 12 hilos)** con `SPAN` y `MoSR` (que son arquitecturas ultraligeras pensadas para ser rapidísimas) procesa las 4,329 texturas en unos pocos minutos.
  * Consejo: en Ajustes → PyTorch → activa **Use CPU** (FP32) y deja `Tile Size = Auto`.

---

## 3. Qué Modelo Aplicar a Cada Carpeta dentro de `Media/`

Tu carpeta `textures extracted/Media/` tiene **4,329 texturas** organizadas exactamente en estas 6 carpetas principales. Aplica cada modelo así para el mejor resultado visual:

| Modelo | Carpetas exactas dentro de `Media/` | Cantidad | Por qué usar este modelo |
| :--- | :--- | :---: | :--- |
| **`2xAoMR_mosr`** | `Media/3ddata/room/`<br>`Media/3ddata/man/`<br>`Media/3ddata/furniture/`<br>`Media/3ddata/door/`<br>`Media/3ddata/item/` | **2,411** | Entrenado con 13,847 texturas 3D reales de videojuegos: mejora madera, piedra, tatami, ropa de Miku/Mafuyu, puertas y muebles sin "plastificar" ni inventar detalles raros. |
| **`2xLiveActionV1_Span`** | `Media/phot2D/` *(fotos pista/fantasmas)*<br>`Media/img/` *(imágenes de guardado)*<br>`Media/item2D/` *(objetos 2D fotorrealistas: carretes, llaves, notas)*<br>*(Opcional dentro de `Media/tim/`: `xb_gallery_pic*` y `xb_photo*`)* | **131+** | Preserva la textura fotográfica, sombras y grano cinematográfico de las fotos de fantasmas, los carretes de película (`07Film`) y las fotos de la galería. |
| **`2x-AnimeSharpV2_MoSR_Sharp`** | `Media/font/` *(fuente del juego)*<br>`Media/tim/` *(menús, HUD, visor de la Cámara Oscura, mapas, botones, pantallas de título, efectos)* | **1,787** | Limpia artefactos de compresión y deja líneas, letras, marcos dorados e iconos del visor súper nítidos y definidos. |

---

## 4. Flujo de Nodos en ChaiNNer (Respetando `Media/` y Subcarpetas)

Repite esta cadena 3 veces (una por cada grupo de carpetas de la tabla anterior) apuntando siempre la salida a la misma carpeta `textures/`:

```text
[Load Images (Iterator)]
   ├── Directory: .../textures extracted/Media/3ddata   (luego Media/phot2D, Media/item2D, Media/tim, etc.)
   ├── Recursive: ON
   │
   ├── Image ──► [Upscale Image] ◄── [Load Model] (ej. 2xAoMR_mosr.pth)
   │                ├── Separate Alpha: ON  (CRÍTICO para pelo, fantasmas, humo, fuentes y UI)
   │                └── Tile Size: Auto (o 256 en RX 570 4 GB)
   │
   └──► [Save Image]
          ├── Directory: .../textures/Media/3ddata      (misma subcarpeta bajo textures/Media/)
          ├── Subdirectory Path: Relative Path          (conecta desde Load Images)
          ├── Image Name: Image Name                    (NO modificar el hash de 16 dígitos)
          └── Image Format: PNG
```

Al terminar, simplemente copia la carpeta **`Media/`** entera dentro de:
* **PC Windows:** `build\pc\release\textures\Media\...` (junto a `FatalProject.exe`)
* **Android:** `/storage/emulated/0/Fatal-Project/textures/Media/...`

Tanto Windows como Android escanean **`textures/`** de forma **100% recursiva** (incluyendo `textures/Media/` y todas sus subcarpetas internas a cualquier profundidad).
