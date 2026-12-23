#!/usr/bin/env bash
# Instala Tabú en ~/.local. Uso: ./install.sh [--con-sonidos] [--con-rse] | --quitar
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
prefix="${PREFIX:-$HOME/.local}"
app=cl.swag.tabu

refresh() {
    update-desktop-database -q "$prefix/share/applications" 2>/dev/null || true
    update-mime-database "$prefix/share/mime" 2>/dev/null || true
    if command -v kbuildsycoca6 >/dev/null; then kbuildsycoca6 >/dev/null 2>&1 || true; fi
}

rse=0; libres=0
for a in "$@"; do case "$a" in
    --quitar)
        rm -f "$prefix/bin/tabu" "$prefix/share/applications/$app.desktop" "$prefix/share/mime/packages/$app.xml" \
            "$prefix/share/icons/hicolor/scalable/apps/$app.svg"
        refresh
        echo "Tabú se quitó. Tus respaldos y los bancos de sonido siguen en ~/.local/share/tabu y ~/.cache/tabu."
        exit 0 ;;
    --con-rse) rse=1 ;;
    --con-sonidos) libres=1 ;;
    *) echo "Uso: ./install.sh [--con-sonidos] [--con-rse] | --quitar" >&2; exit 2 ;;
esac; done

if ! command -v dnf >/dev/null; then
    echo "Este script es para Fedora. En otra distribución, mira «Compilar a mano» en el README." >&2
    exit 1
fi
need=(cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel zlib-devel xz-devel fluidsynth-devel rubberband-devel
    fluid-soundfont-gm innoextract curl shared-mime-info desktop-file-utils)
command -v ffmpeg >/dev/null || need+=(ffmpeg-free)
missing=()
for p in "${need[@]}"; do rpm -q --whatprovides "$p" >/dev/null 2>&1 || missing+=("$p"); done
if ((${#missing[@]})); then
    echo "Faltan paquetes: ${missing[*]}"
    if ((EUID == 0)); then dnf install -y "${missing[@]}"; else sudo dnf install -y "${missing[@]}"; fi
fi

cmake -G Ninja -S . -B build-install -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DPRUEBAS=OFF
cmake --build build-install
cmake --install build-install --strip
refresh
if ((libres)); then QT_QPA_PLATFORM=offscreen "$prefix/bin/tabu" --bajar-libres; fi
if ((rse)); then QT_QPA_PLATFORM=offscreen "$prefix/bin/tabu" --bajar-rse; fi
echo
echo "Listo. Abre Tabú desde el menú de aplicaciones o con: $prefix/bin/tabu"
