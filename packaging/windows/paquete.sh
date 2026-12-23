#!/usr/bin/env bash
# Reúne en una carpeta todo lo que Tabú necesita en Windows. Se corre en MSYS2 UCRT64: paquete.sh carpeta_build destino
set -euo pipefail
build="$1"; out="$2"
bajar() { # dirección, sha256, destino
    curl --fail --silent --show-error --location --retry 3 -o "$3" "$1"
    echo "$2  $3" | sha256sum -c -
}
tmp="$(mktemp -d)"; mkdir -p "$out"/{soundfonts,herramientas,licencias}
cp "$build/tabu.exe" "$out/"; strip "$out/tabu.exe"
qt="$(command -v windeployqt6 || command -v windeployqt || command -v windeployqt-qt6)"
"$qt" --release --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw "$out/tabu.exe"
# Bibliotecas de MSYS2 que usa el programa y sus complementos
find "$out" -name '*.exe' -o -name '*.dll' | while read -r f; do ntldd -R "$f"; done | grep -iE '=> .*ucrt64' | sed -E 's/.*=> (.*) \(0x.*/\1/' | tr '\\' '/' | sort -fu | while read -r d; do
    d="$(cygpath -u "$d")"; [ -e "$out/$(basename "$d")" ] || cp "$d" "$out/"
done
bajar "https://github.com/swag-cl/tabu/releases/download/sonidos-1/FluidR3_GM.sf2.xz" "$GM_SHA" "$tmp/gm.xz"
xz -dc "$tmp/gm.xz" > "$out/soundfonts/FluidR3_GM.sf2"
bajar "https://github.com/swag-cl/tabu/releases/download/sonidos-1/LICENCIA-FluidR3.txt" "$GM_LIC_SHA" "$out/licencias/FluidR3.txt"
bajar "https://github.com/GyanD/codexffmpeg/releases/download/$FFMPEG/ffmpeg-$FFMPEG-essentials_build.zip" "$FFMPEG_SHA" "$tmp/ff.zip"
unzip -q -j "$tmp/ff.zip" '*/bin/ffmpeg.exe' -d "$out/herramientas"
bajar "https://github.com/dscharrer/innoextract/releases/download/1.9/innoextract-1.9-windows.zip" "$INNO_SHA" "$tmp/inno.zip"
unzip -q -j "$tmp/inno.zip" 'innoextract.exe' -d "$out/herramientas"
cp LICENSE "$out/licencias/GPL-3.0.txt"; cp data/fonts/OFL-Bravura.txt "$out/licencias/Bravura.txt"; cp packaging/windows/TERCEROS.txt "$out/licencias/"
rm -rf "$tmp"; du -sh "$out"; ls "$out"
