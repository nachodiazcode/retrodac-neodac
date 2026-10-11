import {access} from 'node:fs/promises';
for(const path of ['site/public/index.html','site/public/login.html','site/public/assets/style.css','site/public/downloads/RetroDAC-NeoDAC-0.14.zip'])await access(path);
console.log('Sitio y descarga preparados.');
