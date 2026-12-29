#!/bin/sh
# Arma el APK con las herramientas de Debian/Ubuntu, sin Android Studio:
#   sudo apt install aapt apksigner zipalign dalvik-exchange default-jdk
# y el android.jar de la plataforma 34 (viene con Android Studio).
# Uso: ANDROID_JAR=/ruta/android.jar ./armar.sh mi-llave.jks alias     (pide la clave de la llave)
set -e
cd "$(dirname "$0")"
LLAVE=${1:?Falta el archivo de la llave}; ALIAS=${2:?Falta el alias}
JAR=${ANDROID_JAR:?Falta ANDROID_JAR: la ruta al android.jar de la plataforma 34}
S=salida; mkdir -p "$S/clases"
aapt package -f -M AndroidManifest.xml -S res -A assets -I "$JAR" -F "$S/base.apk"
javac -encoding UTF-8 -source 8 -target 8 -bootclasspath "$JAR" -d "$S/clases" src/reles/*.java
dalvik-exchange --dex --min-sdk-version=23 --output="$S/classes.dex" "$S/clases"
(cd "$S" && aapt add base.apk classes.dex)
zipalign -f 4 "$S/base.apk" "$S/alineado.apk"
apksigner sign --ks "$LLAVE" --ks-key-alias "$ALIAS" ${CLAVE_LLAVE:+--ks-pass env:CLAVE_LLAVE} --out "$S/Reles-Android.apk" "$S/alineado.apk"
echo "Listo: $S/Reles-Android.apk"
