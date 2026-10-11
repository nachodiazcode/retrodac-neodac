# RetroDAC — prototipo 0.2

Reproductor C++17 con interfaz retro para macOS y Windows. Qt Widgets proporciona la interfaz; QAudioSink envía PCM a la salida elegida. El DAC físico realiza la conversión analógica.

## Incluido

- Enumeración de salidas/DAC y actualización cuando se conectan o desconectan.
- MP3 y FLAC mediante QMediaPlayer y el backend multimedia de Qt.
- WAV RIFF PCM 16/32 bits y float 32 bits mediante QAudioSink; play, pausa, stop y volumen.
- Comprobación del formato soportado por la salida. Si no lo admite, se informa sin convertir automáticamente.
- Información de frecuencia, profundidad y canales enviados al sistema.

## Compilar

Instala CMake 3.21+, un compilador C++17 y Qt 6.5+ con Widgets y Multimedia. En Mac utiliza el kit macOS de Qt y Xcode Command Line Tools. En Windows utiliza el kit MSVC de Qt con Visual Studio 2022 y su carga de trabajo C++.

Desde esta carpeta, sustituye `/ruta/al/kit/Qt` por el directorio que contiene `lib/cmake/Qt6`:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="/ruta/al/kit/Qt"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

En Mac abre `build/RetroDAC.app` (con generadores multiconfiguración estará en `build/Release`). En Windows ejecuta `build/Release/RetroDAC.exe` desde el entorno del kit Qt; para distribuirlo ejecuta `windeployqt` sobre el exe. En Mac utiliza `macdeployqt` sobre el bundle antes de distribuir. Firma y notarización no están configuradas.

Para probar el parser sin Qt:

```sh
cmake -S . -B build-core -DBUILD_PLAYER=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

## Verificar con un DAC

1. Conecta la salida y elige su nombre en el selector.
2. Abre un MP3, FLAC o WAV PCM compatible y empieza con volumen bajo.
3. Pulsa PLAY y comprueba el formato mostrado. Comprueba también la frecuencia en el panel del DAC si dispone de él.
4. Prueba pausa, stop y desconexión del dispositivo.

## Límites actuales

Es un prototipo: carga el WAV completo en memoria, por lo que conviene usar archivos cortos. La ruta WAV directa no admite WAV extensible ni PCM 24 bits. MP3 y FLAC se reproducen por la ruta multimedia, que puede convertir el formato antes de enviarlo a la salida; la compatibilidad concreta depende del backend. ALAC no está incluido en el selector todavía. No incluye efectos vinilo ni ecualizador.

La salida es compartida: no garantiza bit-perfect, modo exclusivo WASAPI ni control de frecuencia del dispositivo Core Audio. El sistema o el driver puede aplicar mezcla o remuestreo. El volumen digital distinto de 100 % altera las muestras. Tampoco mide la calidad analógica del DAC.

Apple Music no está integrado. Antes de implementarlo hay que validar autorización, reproducción oficial y acceso al audio; no se presupone acceso a PCM ni lossless mediante MusicKit.

## Próximas etapas

1. Salida WASAPI exclusiva en Windows y gestión del formato del dispositivo en Core Audio para Mac.
2. Decodificación incremental de FLAC/ALAC/WAV de 24 bits y playlist.
3. Procesamiento opcional con bypass y prevención de clipping.
4. Prueba de MusicKit independiente y posterior integración según sus capacidades.
5. Linux.

Documentación: https://doc.qt.io/qt-6/qaudiosink.html y https://doc.qt.io/qt-6/qmediadevices.html.

## Compilación verificada en este Mac

Se compiló la interfaz con AppleClang 21 y Qt 6.11.2 (Homebrew: `qtbase` y `qtmultimedia`), y pasó la prueba del lector WAV. El ZIP `../RetroDAC-mac-arm64-v0.2.zip` contiene la compilación para este Mac Apple Silicon. Windows todavía no se ha compilado ni probado.

La entrega recomendada es `../RetroDAC-mac-arm64-v0.2.zip`: descomprímela y abre `RetroDAC.app`. Incluye las bibliotecas Qt y su firma local pasó `codesign --verify --deep --strict`. La aplicación arrancó fuera del sandbox; la inspección visual y la reproducción con hardware todavía no se verificaron por falta de permisos de pantalla. El bundle sin comprimir en outputs puede recibir metadatos del servicio de sincronización; usa el ZIP para obtener la copia empaquetada.

En MP3/FLAC el estado y el tiempo vienen de QMediaPlayer. No se presenta una profundidad de bits inventada para esos archivos; la ruta compartida sigue dependiendo del sistema.

## Versión 0.3: playlist

Descarga `../RetroDAC-mac-arm64-v0.3.zip`. Puedes seleccionar varios archivos en Añadir canciones o arrastrar MP3, FLAC y WAV desde Finder a la ventana. Doble clic reproduce una canción; PLAY reproduce la fila seleccionada. Anterior/Siguiente cambian de pista y al terminar se avanza automáticamente. La última canción detiene la secuencia. Los archivos no se copian ni modifican; la playlist es temporal y no se guarda al cerrar. Carpetas y enlaces remotos se ignoran. No se ofrece reproducción gapless todavía.

La prueba `playlist_drop` verifica la aceptación y el orden de varios archivos locales, y descarta tipos ajenos y URLs remotas. `--smoke-playlist archivo.mp3 archivo.flac` ejecuta una prueba de reproducción consecutiva silenciada con dos archivos.

## Motor de audio y Apple Music

C++ sigue siendo el lenguaje del motor y Qt el de la interfaz. Un backend de audio independiente permitiría decodificar MP3/FLAC a PCM y comprobar el formato real del dispositivo, evitando depender solo de QMediaPlayer. Miniaudio es una opción ligera: https://github.com/mackron/miniaudio. Tiene decodificadores MP3/FLAC/WAV, WASAPI y Core Audio. Su backend Core Audio no admite actualmente modo exclusivo; ese control requeriría una implementación específica para Mac. JUCE es una alternativa amplia en C++ (https://github.com/juce-framework/JUCE), con licencia AGPLv3 o comercial.

SFBAudioEngine es una referencia específica para Mac, con ejemplos de reproducción: https://github.com/sbooth/SFBAudioEngine. No se ha incorporado ninguna de estas bibliotecas aún.

Apple Music puede integrarse mediante MusicKit: https://developer.apple.com/musickit/. En Mac la integración nativa usa Swift; en Windows la vía a investigar es MusicKit JS en una superficie web compatible con autenticación y reproducción protegida. Requiere configuración de desarrollador, autorización del usuario y suscripción para reproducir el catálogo completo. Las credenciales privadas de firma no deben incluirse en la app.

La documentación de MusicKit no proporciona una ruta de PCM equivalente a nuestros archivos locales. No se promete procesar sus streams con nuestro motor, ni salida exclusiva ni Hi-Res Lossless en una integración web. La propiedad AudioVariant describe disponibilidad de calidad en el catálogo, no certifica la calidad que está reproduciendo nuestra app. Apple Music sigue pendiente; no hay botón de conexión operativo en esta entrega.

## Versión 0.4: diagnóstico de señal y medidores

Entrega: `../RetroDAC-mac-arm64-v0.4.zip` para Mac Apple Silicon. Cierra la versión anterior antes de abrirla.

- Muestra formato y frecuencia originales mediante AudioToolbox en Mac; en FLAC lee la profundidad original de STREAMINFO cuando está disponible.
- Distingue el formato preferido informado por Qt del formato activo del dispositivo. Intenta consultar la frecuencia nominal mediante Core Audio y muestra "no verificada" si no logra identificarlo.
- Presenta picos L/R en dBFS calculados con muestras reales del archivo, decodificadas a float para análisis. Se miden ventanas de 1024 frames alrededor de la posición de reproducción; pueden omitir transitorios entre ventanas. El análisis no modifica la reproducción y es previo al volumen; no representa una medición eléctrica de la salida del DAC ni una prueba de clipping analógico.
- Muestra el porcentaje actual del volumen y permite guardar un informe de texto.
- Conserva la playlist y los formatos de la versión 0.3.

El análisis nativo está implementado para Mac. En Windows la interfaz informa que la medición no está disponible; Windows todavía no está compilado ni probado. No se certifica bit-perfect, no se controla todavía la frecuencia del DAC y no se ha mejorado el sonido mediante efectos. La implementación sigue en C++; no se necesita migrar el proyecto para añadir Swift donde aporte integración con Apple.

Verificación: compilación, pruebas WAV y arrastre, prueba de reproducción MP3→FLAC silenciada, lectura de metadatos y picos reales MP3/FLAC (incluyendo fin de archivo). Se renderizó y revisó visualmente la interfaz con un FLAC sintético. `probe_test archivo.mp3 archivo.flac` verifica los archivos de prueba de 44100 Hz. La calidad analógica y la audición con hardware no se midieron.

## Versión 0.5: estabilidad y uso diario

Entrega `../RetroDAC-mac-arm64-v0.5.zip`. Se agregaron conservación de la playlist al cerrar, selección de salida guardada, silencio con restauración del volumen anterior, barra de posición para MP3/FLAC cuando el backend permite búsqueda, tecla Espacio para pausa/play, estado de reproducción y eliminación de pistas. No hay autoplay al abrir. El volumen sigue iniciando al 35 %.

La reconexión de salidas conserva el identificador seleccionado cuando sigue disponible; si desaparece se detiene la reproducción. Se invalidan avances automáticos pendientes al detener o cambiar de canción. Nombres de archivo se muestran como texto literal. Se corrigió la consulta UID→AudioDeviceID de Core Audio: se puede leer la frecuencia nominal del dispositivo, sin que eso certifique la integridad de todas las muestras ni la calidad analógica.

Pruebas: WAV, arrastre múltiple, reproducción consecutiva MP3/FLAC, pausa, silencio/restauración, STOP, eliminación y manejo de búsqueda no soportada. En este Mac el backend no anunció búsqueda para los archivos de prueba: la barra queda deshabilitada. La prueba de controles se ejecuta con `--smoke-controls archivo.mp3 archivo.flac`. Interfaz renderizada y revisada. La persistencia se implementa mediante QSettings; no escribe preferencias durante pruebas o previews.

Esta versión mejora funcionamiento y diagnóstico. No añade remuestreo ni efectos, no implementa salida exclusiva ni selección automática de frecuencia y no certifica superioridad audible frente a otros reproductores. Apple Music y compilación de Windows siguen pendientes.

## Versión 0.6: motor nativo macOS

Entrega `../RetroDAC-mac-arm64-v0.6.zip` para Mac Apple Silicon. MP3, FLAC y WAV se decodifican progresivamente mediante ExtAudioFile (AudioToolbox) y se entregan a QAudioSink con la frecuencia y cantidad de canales originales. No se carga el archivo completo. El transporte, pausa, búsqueda y fin de pista están bajo control de RetroDAC. Windows conserva el motor anterior y sigue pendiente de compilación.

El PCM entregado es float de 32 bits; WAV PCM entero de 32 bits conserva su formato entero. Float de 32 bits puede representar exactamente PCM entero de 16 y 24 bits normalizado, pero no todos los enteros de 32 bits. Esta versión no certifica preservación de todos los formatos exóticos ni FLAC de 32 bits. Una salida que no soporte el formato recibe un mensaje; no se solicita remuestreo automáticamente. QAudioSink sigue siendo una salida compartida: el sistema o driver pueden convertir el audio.

La opción "Ajustar frecuencia de la salida al archivo" viene apagada. Al activarla, PLAY solicita la frecuencia nominal original al dispositivo mediante Core Audio. El panel muestra la respuesta y lee el valor nominal por separado: una solicitud aceptada no es prueba bit-perfect. El cambio puede afectar otras apps que usan el mismo dispositivo. Al detener o cerrar se intenta restaurar la frecuencia anterior, siempre que siga en el valor solicitado. No hay garantía de restauración ante cierre forzado, desconexión o cambios externos. Si el dispositivo rechaza el ajuste se informa.

Verificación realizada: muestras WAV/FLAC de prueba de 16 bits comparadas una por una con el PCM de referencia (igualdad exacta tras normalizar a float), lectura y búsqueda de MP3, búsqueda/pausa/STOP, reproducción consecutiva sin avanzar al mero fin de la decodificación, cambio 44100→48000 Hz y restauración a 44100 en la salida de este Mac. Se revisó la interfaz renderizada. Estas comprobaciones no miden salida analógica ni certifican superioridad audible. Pruebas adicionales: `native_test archivo.wav archivo.flac archivo.mp3` con versiones de la misma señal PCM16, y `rate_test` (modifica temporalmente la frecuencia de la salida predeterminada y la restaura).

La lectura es síncrona por bloques y está protegida con mutex. Aún falta predecodificación en segundo plano para discos lentos, reproducción gapless, backend exclusivo y validación con distintos DACs. El medidor sigue analizando ventanas del archivo, no la señal eléctrica del DAC. Apple Music no está integrado.

## Versión 0.7: prelectura y decodificación en segundo plano

Entrega `../RetroDAC-mac-arm64-v0.7.zip`. El motor macOS decodifica en un hilo de trabajo y alimenta un búfer circular de hasta dos segundos de PCM, con un límite de 8 MiB. La entrega al QAudioSink copia datos ya preparados: no hace lectura de disco ni decodificación dentro de `readData`. Esto reduce dependencia de la velocidad del disco y del decodificador; no añade detalle ni efectos al archivo.

El panel muestra milisegundos preparados y un contador de peticiones de lectura sin datos durante la reproducción. Ese contador no es una medición de glitches físicos, distorsión ni ruido del DAC. La carga y la búsqueda pueden esperar hasta 1,5 s para recibir el primer bloque; la decodificación del resto se realiza en segundo plano. El hilo se detiene y reúne antes de sustituir un archivo, buscar o destruir el motor. El medidor sigue utilizando un análisis separado del archivo en ventanas pequeñas.

Pruebas verificadas con archivos sintéticos de cinco segundos (más largos que el búfer): igualdad exacta de todas las muestras WAV/FLAC PCM16 normalizadas a float, lectura progresiva MP3, recarga del búfer circular, cinco búsquedas consecutivas a distintas posiciones y comparación con los segmentos de referencia, pausa, silencio/restauración, STOP, eliminación y reproducción completa de MP3→FLAC. La interfaz se renderizó y revisó con prelectura de 2000 ms y contador cero. El controlador de frecuencia de 0.6 se conserva.

No hay certificación bit-perfect, mejora audible medida, salida exclusiva ni integración Apple Music. Esta versión está empaquetada para Mac Apple Silicon; Windows permanece pendiente de validación. El cambio mejora la robustez de entrega manteniendo el contenido musical, y no promete una diferencia audible si antes no había cortes.

## Versión 0.8: interfaz y navegación

Entrega `../RetroDAC-mac-arm64-v0.8.zip`. Nueva jerarquía visual con canción, transporte, nivel y volumen arriba; playlist con búsqueda inmediata, arrastre múltiple y acceso a añadir archivos mediante Cmd+O. Diagnóstico y ajuste de frecuencia en un panel desplegable, con desplazamiento para ventanas pequeñas. Conserva el motor de audio de 0.7. La búsqueda filtra la vista; no cambia el orden de reproducción. Interfaz compilada y revisada mediante renderizado; controles verificados con audio sintético. Windows sigue pendiente de compilación y validación.

## Versión 0.9: temas

Selector con cuatro apariencias: Menta, Winamp clásico, Ámbar y Claro/plata. La elección se conserva al cerrar y abrir. El clásico recrea colores, pantalla verde y bordes del Winamp tradicional; no es una réplica exacta de su distribución ni implementa sus skins WSZ. Cambiar tema no altera reproducción ni volumen. Se revisaron los temas clásico y claro mediante renderizado.

## Versión 0.10: gestión de playlist

Selección múltiple con Cmd/Ctrl y Shift, botón Quitar con cantidad seleccionada, Backspace/Delete con foco en playlist, Limpiar lista y estado vacío completo. Borrar otras canciones preserva la pista activa; quitar la actual la detiene y deja una restante lista sin iniciar automáticamente. Buscar deselecciona las filas ocultas para evitar borrados inadvertidos. El atajo Espacio queda en la playlist para permitir escribir espacios en el buscador. Arrastre múltiple y abrir varios archivos conservados. Controles clásicos de igual ancho y diagnóstico legible en tema claro. Prueba `--smoke-library` con tres archivos verifica borrado, conservación de pista, limpieza, recarga, cambio de temas, incorporación de 60 canciones y selección con búsqueda.

Verificación adicional de 0.10: corregido CFRelease con URL nula al limpiar la lista; prueba de gestión múltiple y carga de 60 pistas completada, pruebas WAV/arrastre completadas.

## Versión 0.11: biblioteca y NeoDAC

TagLib 2 lee título, artista, artista del álbum, álbum y compositor de MP3, FLAC y WAV sin escribir en los archivos. La lista permite filtrar por álbum, artista o compositor y buscar en esos campos; la vista Álbumes muestra miniaturas. Agrupación por artista del álbum + nombre de álbum; registros sin etiquetas se muestran como desconocidos, no se identifican por huella acústica ni se consultan servicios externos. Los filtros no cambian el orden de reproducción.

Carátula: imagen integrada (preferencia por Front Cover), o cover.jpg/cover.png, folder.jpg/folder.png, front.jpg/front.png en la misma carpeta. Una imagen de carpeta se aplica a sus pistas: conviene una carpeta por álbum. NeoDAC toma un tono predominante de la imagen, genera fondos oscuros y acentos legibles, y actualiza el estilo al cambiar canción. Sin imagen usa una paleta neutra. El motor de audio no cambia. No sincroniza biblioteca ni portadas de Apple Music.

Pruebas: etiquetas y portada integrada en WAV/FLAC/MP3, Unicode, portada de carpeta, paleta y hashes antes/después de lectura. Prueba de interfaz `--smoke-catalog demo.flac demo.mp3 plain.wav` comprueba agrupación por álbum, filtros de artista/compositor, búsqueda, NeoDAC y limpieza.

Fuentes del lector: https://taglib.org/api/classTagLib_1_1FileRef.html. TagLib 2.3.2 de Scott Wheeler y colaboradores, licencias LGPL/MPL incluidas en licenses/.

Verificación del ZIP 0.11 descomprimido: interfaz nativa macOS, agrupación y filtros, portada, NeoDAC, controles de reproducción; auditoría de dependencias sin Homebrew externo y firma ad hoc verificada. Windows todavía pendiente de compilación.

## Versión 0.15: búsqueda de carátulas en iTunes

- **Fuente de carátulas** (`readTrackInfo` en `catalog.cpp`): primero la imagen incrustada (PICTURE, prioridad *Front Cover*), luego `cover/folder/front` JPG/PNG en la carpeta del tema y del álbum (padre si es `Disc N`/`CD N`).
- **Búsqueda en línea** (`main.cpp`): el botón «Buscar carátula · iTunes» consulta `https://itunes.apple.com/search?entity=album` por álbum + artista mediante `QNetworkAccessManager`, muestra hasta 8 candidatos con miniatura y, al elegir, descarga la imagen a 600×600 (sustituyendo `100x100bb` por `600x600bb`) y la escribe como `cover.jpg` en la carpeta del álbum. Actualiza la portada en vivo, la caché de iconos de álbum y el tema NeoDAC.
- **Prueba sin GUI:** `--search-cover "álbum artista"` imprime los candidatos encontrados (título | artista | año | URL 600×600) y sale. Sirve para verificar TLS y el parseo de la API.
- Sin clave de API. Solo se envía el texto de álbum/artista a Apple; la música no sale del equipo. La carátula se guarda junto a la música si la carpeta tiene permiso de escritura.

## Versión 0.14: ALAC, 24 bits, salida exclusiva y MusicKit

- **ALAC (`.m4a`/`.alac`):** admitido en el selector y el arrastre; el motor nativo `ExtAudioFile` lo decodifica de forma incremental. `native_test archivo.wav archivo.m4a archivo.flac` verifica igualdad exacta de las muestras ALAC frente al mismo PCM16.
- **WAV 24 bits:** `readWave` acepta PCM de 16, 24 y 32 bits. `expandPacked24` expande las muestras de 24 bits a 32 bits justificadas a la izquierda para la ruta PCM directa (QAudioFormat no tiene formato de 24 bits). Cubierto por `wav_test`.
- **Salida exclusiva:** `DeviceHogGuard` solicita `kAudioDevicePropertyHogMode` (modo hog) sobre el dispositivo y lo libera al detener. Si otra app controla la salida o no es posible, se informa. Casilla «Salida exclusiva · modo hog» en el panel de ajustes. Solo macOS.
- **MusicKit:** puente en Swift (`src/MusicKitBridge.swift`) compilado con `swiftc` y enlazado al binario. El botón «Apple Music · MusicKit» solicita autorización mediante `MusicAuthorization.request()`. No entrega PCM del catálogo ni promete salida exclusiva. Requiere macOS 12+.
- **Ajuste de ventana:** la ventana se redimensiona y centra según `availableGeometry`, evitando quedar fuera en pantallas pequeñas.
- **Corrección:** `--render-preview` capturaba `index` por referencia fuera de ámbito (stack-use-after-scope) y provocaba caída; ahora se captura por valor.

El motor sigue siendo compartido salvo que se active la salida exclusiva; ni el ajuste de frecuencia ni el modo hog garantizan bit-perfect. Windows y Linux siguen pendientes.
