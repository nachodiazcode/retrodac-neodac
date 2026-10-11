# RetroDAC · NeoDAC

Reproductor C++/Qt para macOS Apple Silicon y portal privado de descarga en Netlify.

- `native/`: código del reproductor, pruebas e instrucciones de compilación.
- `site/public/`: login y portal web; el reproductor se ejecuta como app de escritorio.
- `netlify/functions/`: login/logout, con hash scrypt y JWT en cookie Secure + HttpOnly.
- `netlify/edge-functions/`: valida JWT antes de servir el portal o cualquier descarga directa.
- `site/lib/`: firma y verificación HS256 mediante Web Crypto; valida audiencia, emisor, sujeto y vencimiento.

## Desarrollo y despliegue

Node.js 22 o posterior. `npm test` ejecuta las pruebas de autenticación; no requiere credenciales reales.

Configurar en Netlify `AUTH_USERNAME`, `AUTH_PASSWORD_SALT` (hex), `AUTH_PASSWORD_HASH` (64 bytes scrypt en hex), `JWT_SECRET` (aleatorio, 64 caracteres o más). No guardar estas variables en Git. Ver `.env.example`. JWT vence a las 8 horas; el logout elimina la cookie. Rotar la clave invalida sesiones existentes. El límite de login está declarado en Netlify: 10 intentos por IP en 60 segundos.

Para publicar desde una copia nueva del repo, descargar primero el instalador de la release privada:

```sh
gh release download v0.15 --repo nachodiazcode/retrodac-neodac --pattern 'RetroDAC-NeoDAC-0.15.zip' --dir site/public/downloads
npm test
npm run build
netlify link --id ccc80aa2-904b-473a-a68e-f9f709db0d51
netlify deploy --prod --context production
```

El instalador no se guarda en Git: está en la release privada y en el deploy protegido. El primer despliegue se realiza mediante CLI; el repo no tiene publicación automática configurada.

## Referencias

[Netlify Edge Functions](https://docs.netlify.com/build/edge-functions/api/) · [Rate limiting](https://docs.netlify.com/manage/security/secure-access-to-sites/rate-limiting/) · [TagLib](https://taglib.org/api/classTagLib_1_1FileRef.html).

El software no certifica salida bit-perfect ni superioridad frente a otros reproductores. Windows no está validado. Apple Music puede autorizarse con MusicKit, pero el catálogo se reproduce dentro de la app de Apple Music: MusicKit no entrega PCM a este motor. Las canciones y bibliotecas personales no se suben al sitio.

## 0.15: búsqueda de carátulas en iTunes

Si un tema no trae carátula integrada ni `cover.jpg`/`folder.jpg`, el botón **Buscar carátula · iTunes** consulta la API pública de iTunes (sin clave) por álbum + artista, muestra los candidatos con miniatura y, al elegir uno, descarga la imagen a 600×600 y la guarda como `cover.jpg` en la carpeta del álbum (o en la carpeta del álbum padre si el tema está en `Disc N`/`CD N`). La portada elegida se aplica al instante y alimenta el tema NeoDAC.

Criterio de carátulas, en orden: (1) imagen incrustada con prioridad *Front Cover*; (2) `cover/folder/front` en JPG/PNG en la carpeta; (3) búsqueda en línea bajo petición. La búsqueda requiere conexión y solo envía el texto de álbum/artista a Apple; la música no se sube. La elección es manual: iTunes devuelve coincidencias y no se garantiza que el primer resultado sea el correcto. No descarga carátulas automáticamente en segundo plano.

## 0.14: ALAC, 24 bits, salida exclusiva y ajuste de ventana

- **ALAC:** se admiten archivos `.m4a`/`.alac`; el motor nativo macOS los decodifica sin pérdida mediante Core Audio. Verificado bit-exacto contra el mismo PCM16 en WAV y FLAC (prueba `native_test`).
- **WAV de 24 bits:** el lector acepta PCM entero de 16, 24 y 32 bits y float de 32 bits. Para la ruta PCM directa, las muestras de 24 bits se expanden a 32 bits justificadas a la izquierda, porque QAudioFormat no expone un formato de 24 bits.
- **Salida exclusiva (Core Audio hog mode):** la casilla «Salida exclusiva · modo hog» solicita el control exclusivo del dispositivo; se libera al detener. Si otra app lo controla, se informa sin forzarlo.
- **Ajuste de frecuencia:** se conserva el control de frecuencia nominal del dispositivo y su restauración (0.6).
- **Ajuste de ventana:** la ventana se redimensiona y centra según el área disponible de la pantalla; en pantallas pequeñas evita quedar fuera.
- **Apple Music · MusicKit:** botón de autorización. Solicita permiso mediante MusicKit (puente en Swift). No promete PCM del catálogo, salida exclusiva ni reproducción dentro de este motor.
- Corrección: `--render-preview` dejaba de funcionar por una captura por referencia de una variable fuera de ámbito (stack-use-after-scope), detectada con AddressSanitizer.

No certifica bit-perfect ni calidad analógica; un FLAC/ALAC conserva sin pérdida lo que se codificó, incluso si la fuente ya era con pérdida. La calidad depende del archivo, la salida y los audífonos.

## 0.12: importar carpetas

Arrastra una carpeta sobre el reproductor para importar MP3, FLAC y WAV de sus subcarpetas. Se abre la vista de álbumes y, si hay un solo álbum, queda seleccionado. Las etiquetas tienen prioridad; sin etiqueta se utiliza el nombre de la carpeta. Carpetas Disc 1/CD 1 usan el nombre y la portada del directorio padre. Se admiten cover, folder y front en JPG/PNG sin distinguir mayúsculas; la portada incrustada tiene prioridad. Los archivos se ordenan naturalmente y los enlaces simbólicos no se recorren.

## 0.13: análisis de fuente

Carga una canción y pulsa **Analizar fuente · espectrograma**. Lee el códec real mediante Core Audio (no la extensión), representa un espectrograma por segmentos y detecta cortes bruscos persistentes. El informe muestra formato original, frecuencia, bits cuando están disponibles, canales, duración, cantidad muestreada y evidencia. Permite guardar texto y PNG; cerrar cancela el trabajo. Se ejecuta en un hilo separado, sin alterar la reproducción ni escribir en los archivos musicales.

**Límite:** un FLAC puede guardar sin pérdida una fuente que ya era MP3. Un corte también puede venir del máster. La presencia de frecuencias altas tampoco garantiza una fuente original. Los resultados son indicios de ancho de banda, no certificados, porcentajes de calidad ni verificación de integridad FLAC/MD5.

Método: hasta 160 segmentos repartidos, FFT 8192, ventana Hann, potencia de cada canal calculada por separado y promediada. Ventanas activas RMS > −60 dBFS. Busca cortes entre 12 y 20,5 kHz (limitados por Nyquist), caída local ≥25 dB y persistencia ≥70 % de ventanas activas. No analiza la historia de fuentes de baja frecuencia de muestreo o señales insuficientes.

Pruebas reproducibles en macOS: genera señales sintéticas con `python native/tests/spectral_fixtures.py /tmp/retrodac-fixtures` (NumPy, flac y lame). Configura CMake con `-DSPECTRAL_FIXTURES=/tmp/retrodac-fixtures`; ejecuta CTest. Incluye banda completa, filtrado, MP3 convertido a FLAC, MP3 renombrado, contrafase, silencio, señal débil, audio corto, cancelación, error de lectura y hashes que verifican que el audio no se modifica.

Referencias: [FLAC FAQ](https://www.xiph.org/flac/faq.html), [FFT y espectro](https://manual.audacityteam.org/man/plot_spectrum.html).
