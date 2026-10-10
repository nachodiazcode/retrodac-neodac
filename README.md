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
gh release download v0.12 --repo nachodiazcode/retrodac-neodac --pattern 'RetroDAC-NeoDAC-0.12.zip' --dir site/public/downloads
npm test
npm run build
netlify link --id ccc80aa2-904b-473a-a68e-f9f709db0d51
netlify deploy --prod --context production
```

El instalador no se guarda en Git: está en la release privada y en el deploy protegido. El primer despliegue se realiza mediante CLI; el repo no tiene publicación automática configurada.

## Referencias

[Netlify Edge Functions](https://docs.netlify.com/build/edge-functions/api/) · [Rate limiting](https://docs.netlify.com/manage/security/secure-access-to-sites/rate-limiting/) · [TagLib](https://taglib.org/api/classTagLib_1_1FileRef.html).

El software no certifica salida bit-perfect ni superioridad frente a otros reproductores. Windows no está validado; Apple Music no está integrado. Las canciones y bibliotecas personales no se suben al sitio.

## 0.12: importar carpetas

Arrastra una carpeta sobre el reproductor para importar MP3, FLAC y WAV de sus subcarpetas. Se abre la vista de álbumes y, si hay un solo álbum, queda seleccionado. Las etiquetas tienen prioridad; sin etiqueta se utiliza el nombre de la carpeta. Carpetas Disc 1/CD 1 usan el nombre y la portada del directorio padre. Se admiten cover, folder y front en JPG/PNG sin distinguir mayúsculas; la portada incrustada tiene prioridad. Los archivos se ordenan naturalmente y los enlaces simbólicos no se recorren.
