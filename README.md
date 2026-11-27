# KENSHIN X
**by Puro Sampling**

![Kenshin X](Assets/icon_256.png)

Sampler / chopeador con interfaz de espíritu samurái y aventura de cazadores (inspirada en el anime clásico, con arte original). Cargas un audio, lo cortas en slices y lo tocas por MIDI o con los pads.

Formatos:
- **VST3** (Windows y Mac): FL Studio, Ableton Live, Reaper, Cubase, Bitwig, etc.
- **Standalone**: ejecutable propio, sin DAW (`Kenshin X.exe` en Windows, `.app` en Mac)
- **AU** (solo Mac): Logic, GarageBand

## Diseño

- **Tinta y papel**: la forma de onda está dibujada en tinta sumi sobre papel washi. Los cortes son marcadores carmesí con rombo, como tajos de katana.
- **Emblema X**: dos tajos cruzados junto al título.
- **Aura jade**: el slice que suena brilla en verde, como un aura. La placa del pad que suena también se ilumina en jade.
- **Placas de cazador**: los 16 pads son credenciales de papel numeradas. La placa dorada es el slice seleccionado.
- **Carta Nen**: el hexágono de la cabecera muestra seis valores en vivo: gain, attack, release, pitch, BPM y cantidad de slices.
- **Panel de olas**: los knobs van sobre un patrón de olas japonesas. Las casillas activas se marcan con una X carmesí.

Todo el arte es dibujado por código (no usa imágenes, personajes ni logos de ninguna serie).

## Nota sobre el nombre

"Kenshin X" evoca el nombre de una serie y de su personaje, que pertenecen a sus dueños. Para uso personal o entre amigos no hay problema, pero si vas a publicar el plugin en tiendas o redes de forma amplia, conviene revisar si prefieres un nombre propio y original. Cambiarlo es sencillo: `PRODUCT_NAME` en `CMakeLists.txt`, el texto del título en `PluginEditor.cpp` y `getName()` en `PluginProcessor.h`.

## Icono e instalador

- El icono (`Assets/icon_1024.png`, `icon_256.png`, `icon.ico`) se incluye en el **Standalone**: aparece en el `.exe` de Windows, en la ventana y la barra de tareas, y en el `.app` de Mac.
- **Instalador de Windows**: `installer/KenshinX.iss` (Inno Setup). Instala el VST3 en `C:\Program Files\Common Files\VST3` y, si quieres, el Standalone con acceso directo. En GitHub, el workflow lo crea solo y queda en **Actions > Artifacts > KenshinX-instalador-windows**.
- Para crearlo en tu PC: instala [Inno Setup](https://jrsoftware.org/isinfo.php), compila en Release y ejecuta `iscc installer\KenshinX.iss`. El instalador queda en `build\installer\`.
- **Mac**: no lleva instalador. Arrastra `Kenshin X.vst3` (y `.component` para AU) a `/Library/Audio/Plug-Ins/` y la app a Aplicaciones.
- Si cambias el logo, regenera los tres archivos con el mismo nombre en `Assets/`.

## Compilar

Necesitas CMake 3.22+, Git y un compilador (Visual Studio 2022 en Windows, Xcode en Mac).

```
cmake -B build
cmake --build build --config Release
```

Los binarios quedan en `build/KenshinX_artefacts/Release/`.
Por defecto el plugin tambien se copia a la carpeta de plugins del sistema. Para evitarlo: `-DCOPY_AFTER_BUILD=OFF`.

### Compilar para Windows y Mac sin tener ambos equipos

Sube esta carpeta a un repositorio de GitHub. El workflow `.github/workflows/build.yml` compila
Windows y Mac automaticamente. Los binarios aparecen en la pestana **Actions > Artifacts**.

## Instalar

**VST3**
- Windows: copia `Kenshin X.vst3` a `C:\Program Files\Common Files\VST3`
- Mac: copia a `/Library/Audio/Plug-Ins/VST3`

**FL Studio**: Options > Manage plugins > Find installed plugins. Aparece como generador (instrumento).

**Ableton Live**: Preferences > Plug-Ins > activa "Use VST3 Plug-In System Folders" y pulsa Rescan.

**Standalone**: se ejecuta directo. El boton de ajustes de audio permite elegir la salida y el dispositivo MIDI.

Como no esta firmado, Windows (SmartScreen) y macOS (Gatekeeper) pueden mostrar una advertencia la primera vez.
En Windows: "Mas informacion > Ejecutar de todas formas". En Mac: clic derecho > Abrir.

## Uso

### Onda, zoom y chop
- **Cargar** o arrastrar un archivo (WAV, AIFF, FLAC, OGG, MP3) sobre la onda
- **Rueda del mouse**: zoom. **Shift + rueda** (o gesto horizontal): scroll. Tambien hay barra de scroll abajo
- **Click** en un slice: lo selecciona y suena mientras mantienes
- **Doble click**: agrega marcador
- **Arrastrar** un marcador: lo mueve (con snap a cruce por cero)
- **Click derecho o Ctrl+click** en un marcador: lo borra
- **Grid 8 / 16**: corta en partes iguales
- **Auto-chop**: detecta transientes. Umbral mas alto = menos cortes

### MIDI
Slice 1 = C1 (nota 36), slice 2 = C#1, etc. (hasta 64 slices). Los 16 pads tocan los primeros 16.
**One-shot** activado: el slice suena completo. Desactivado: corta al soltar la nota.

### Ajustes por slice
Selecciona un slice (click en la onda o en un pad) y edita el panel **SLICE**:
Pitch (semitonos, se suma al global), Gain (dB, se suma al global), Attack y Release propios, y **Reverse**.
Attack/Release en `GLOBAL` usan los valores del panel global. Doble click en un knob lo resetea.
Los ajustes de cada slice se guardan con el proyecto.

### BPM y time-stretch
- **DETECTAR**: calcula el BPM del sample (rango 70 a 180). Si sale al doble o a la mitad, usa **/2** o **x2**. Tambien puedes escribirlo a mano
- **WARP** apagado: modo sampler clasico, el pitch cambia la velocidad
- **WARP** encendido: los slices se estiran al tempo destino sin cambiar el tono. Pitch y tempo son independientes
- **DAW SYNC** activado: el tempo destino es el del DAW. En Standalone (o con DAW SYNC apagado) se usa el knob **TEMPO**
- El time-stretch es granular, pensado para chops de percusion y samples. Con estiramientos extremos puede sonar a "granos"

### Exportar
- **EXPORT WAV**: escribe cada slice como WAV 24 bit en la carpeta que elijas (con reverse aplicado y fundidos cortos anti-clic)
- **EXPORT MIDI**: guarda un .mid con cada slice en su posicion original, usando el BPM del sample. Al tocarlo con Kenshin X reconstruyes el loop

El estado (parametros, ruta del audio, slices y sus ajustes) se guarda con el proyecto del DAW.
Si mueves el archivo de audio de carpeta, hay que volver a cargarlo.

## Distribucion gratuita y licencia

Puedes regalar el plugin gratis, pero JUCE tiene sus propias condiciones. Hay dos caminos:

1. **Codigo abierto (AGPLv3)**: publicas el codigo en GitHub y lo distribuyes gratis, sin pantalla de aviso.
2. **JUCE Personal**: licencia gratuita para proyectos con ingresos bajos, pero muestra una pantalla "Made with JUCE" al abrir.

Revisa los terminos vigentes en https://juce.com/juce-licensing antes de publicar.
