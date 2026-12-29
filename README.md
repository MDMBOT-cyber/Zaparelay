# Zaparelay

Zapatilla de 6 tomas con 4 tomas programables por relé. Este repositorio tiene **Relés**, la app gratis y de código abierto que la controla por Bluetooth desde iPhone, Android, Mac, Windows o el navegador.

También sirve para cualquier otro proyecto con una placa de 4 relés compatible.

![Pantallas de la app](capturas/pantallas.png)

- **Control:** encendé y apagá cada relé o todos juntos.
- **Escenas:** guardá combinaciones y aplicalas con un toque.
- **Horarios:** elegí a qué hora se apaga y se enciende cada relé, y qué días.
- **A tu gusto:** nombre y color propios para cada relé.

## Descargas

| Equipo | Archivo |
|---|---|
| Android 6 o posterior | [Reles-Android.apk](https://github.com/MDMBOT-cyber/Zaparelay/raw/main/descargas/Reles-Android.apk) |
| Mac con chip Apple (M1 o posterior) | [Reles-Mac-Apple-Silicon.tar.xz](https://github.com/MDMBOT-cyber/Zaparelay/raw/main/descargas/Reles-Mac-Apple-Silicon.tar.xz) |
| Mac con Intel | [Reles-Mac-Intel.tar.xz](https://github.com/MDMBOT-cyber/Zaparelay/raw/main/descargas/Reles-Mac-Intel.tar.xz) |
| Windows 10 u 11 de 64 bits | [Instalar-Reles-Windows.exe](https://github.com/MDMBOT-cyber/Zaparelay/raw/main/descargas/Instalar-Reles-Windows.exe) |
| iPhone y iPad (iOS 16 o posterior) | [Reles-iPhone-sin-firmar.ipa](https://github.com/MDMBOT-cyber/Zaparelay/raw/main/descargas/Reles-iPhone-sin-firmar.ipa) |

**El archivo de iPhone no se instala tocándolo.** Apple exige que cada persona lo firme con su propio Apple ID, usando un programa de instalación desde una computadora, o que compile la app [con Xcode](#iphone-ios). Con una cuenta gratis vence a los 7 días.

En Mac, abrí el archivo descargado para descomprimirlo y arrastrá **Reles** a Aplicaciones. Las sumas para verificar las descargas están en [SHA256.txt](descargas/SHA256.txt).

Las apps no tienen firma paga, así que el sistema muestra un aviso la primera vez:

- **Android:** permití instalar apps desde el navegador o el administrador de archivos.
- **Mac:** abrila, cerrá el aviso y autorizala en Configuración del Sistema > Privacidad y seguridad.
- **Windows:** tocá **Más información** y **Ejecutar de todas formas**.

Descargalas solo desde este repositorio.

**Estado de las pruebas:** iPhone y Mac con chip Apple se probaron con una placa real. Android, Windows, Mac Intel, ESP8266 y el archivo `.ipa` de iPhone todavía no se probaron en equipos reales. Si la probás, contá cómo te fue en [Issues](../../issues).

## Seguridad

Los relés pueden manejar tensión de red (110/220 V), que puede matar. Cortá la corriente antes de cablear y, si no tenés experiencia, llamá a un electricista. No uses este proyecto donde una falla pueda lastimar a alguien. Para motores y bombas, usá un contactor.

La app muestra la última orden enviada, no el estado real del relé.

## Placas compatibles

Probada con una placa de 4 relés de 12 V con módulo Bluetooth **JDY-33**. Debería funcionar con otras que usen las mismas órdenes, a 9600 baudios:

| Relé | Activar | Desactivar |
|---|---|---|
| 1 | `A0 01 01 A2` | `A0 01 00 A1` |
| 2 | `A0 02 01 A3` | `A0 02 00 A2` |
| 3 | `A0 03 01 A4` | `A0 03 00 A3` |
| 4 | `A0 04 01 A5` | `A0 04 00 A4` |

El iPhone necesita que la placa tenga Bluetooth BLE. El JDY-33 aparece como `JDY-33-BLE`.

Por defecto, la app supone que la carga está en el contacto NC (encendida en reposo). Si los botones hacen lo contrario, cambiá **Ajustes > Normalmente encendido**.

## Compilarla

### iPhone (`ios/`)

Necesitás una Mac con Xcode y un Apple ID.

1. Abrí `ios/Reles.xcodeproj`.
2. En **Signing & Capabilities**, elegí tu equipo y cambiá `com.ejemplo.reles` por un identificador tuyo.
3. Elegí tu iPhone y tocá ▶.

Con una cuenta gratis de Apple, la app vence a los 7 días y hay que instalarla de nuevo.

### Android (`android/`)

El script `android/armar.sh` arma el APK sin Android Studio. Las herramientas que necesita están explicadas al principio del archivo.

Usa Bluetooth BLE, así que no hace falta vincular la placa antes. En Android 11 y anteriores pide el permiso de ubicación porque el sistema lo exige para buscar por Bluetooth; la app no usa tu ubicación.

### Mac y Windows (`escritorio/`)

Necesitás [Node.js](https://nodejs.org).

```
cd escritorio
npm install
npm start          # la abre
npm run mac        # arma la app para Mac (desde una Mac)
npm run windows    # arma el instalador (desde Windows)
```

Vinculá la placa en el Bluetooth de la computadora antes de tocar **Conectar**.

### Navegador (`web/`)

Publicá la carpeta en cualquier sitio con HTTPS y abrila con Chrome. Se puede instalar como app. En iPhone, Safari no permite usar Bluetooth desde una página.

### ESP8266 o ESP32 (`esp8266/`), opcional

Conecta la placa al WiFi. Así los horarios funcionan sin tener ningún celular cerca. La conexión está explicada al principio de `ControlReles.ino`. **Cambiá la clave `reles1234` antes de cargarlo.**

## Límites

- En iPhone, Android, Mac, Windows y navegador, los horarios corren con la app abierta y conectada.
- La placa acepta la orden de cualquiera que pueda vincularse. Cambiá el PIN de fábrica del módulo.

## Privacidad y licencia

No junta datos: ver [PRIVACIDAD.md](PRIVACIDAD.md). Licencia [MIT](LICENSE).
