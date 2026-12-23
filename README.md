# Tabú

Editor de tablaturas nativo para Linux. Abre archivos de Guitar Pro (`.gp`, `.gpx`, `.gp5`, `.gp4` y `.gp3`), los edita, los reproduce y guarda en `.gp`.

Está hecho en C++ con Qt 6. Lo que hace y lo que falta está en [docs/INVENTARIO.md](docs/INVENTARIO.md).

![Tabú con la pedalera abierta](docs/captura.png)

## Instalar en Fedora

```sh
git clone https://github.com/swag-cl/tabu.git
cd tabu
./install.sh
```

El script instala lo necesario con `dnf` (pide tu contraseña), compila Tabú y lo deja en `~/.local`, con su entrada en el menú de aplicaciones. Para quitarlo: `./install.sh --quitar`.

Para tener los sonidos RSE de guitarra, bajo y batería, abre Tabú y elige **Sonido → Descargar bancos RSE desde Arobas…**, o instala con `./install.sh --con-rse`.

## Compilar a mano

```sh
sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel zlib-devel \
  fluidsynth-devel rubberband-devel fluid-soundfont-gm ffmpeg-free innoextract
cmake -G Ninja -B build
ninja -C build
./build/tabu
```

`ffmpeg` se usa solo para leer grabaciones y para exportar en MP3, FLAC u OGG.

## Bancos RSE de Guitar Pro 5

Sin ellos, todo suena con el banco General MIDI del sistema. Tabú los descarga del servidor de Arobas Music:

```sh
sudo dnf install innoextract
tabu --bajar-rse
```

Si ya tienes los instaladores (`RSE_GUITARS.exe` y similares), usa **Sonido → Importar bancos RSE…** o `tabu --importar-rse archivos…`. Se abren sin ejecutarlos. Quedan en `~/.local/share/tabu/tabu/rse`, con una copia lista para tocar en `~/.cache/tabu/tabu/rse`. Son sonidos propietarios de Arobas Music: no se incluyen en este repositorio (`data/sounds/` está en `.gitignore`) ni dentro de las canciones que guardas.

## Pruebas

```sh
./build/prueba-lectura carpeta_con_tablaturas carpeta_de_salida   # leer, guardar y volver a leer
./build/prueba-audio tablatura_con_audio.gp                       # sincronía con la grabación
TABU_RSE=carpeta_con_bancos ./build/prueba-rse                    # afinación y volumen de los bancos RSE
./build/prueba-efectos                                            # estabilidad y consumo de los efectos
QT_QPA_PLATFORM=offscreen ./build/prueba-azar 1 40                # acciones al azar durante 40 s
```

## Licencia y créditos

Tabú es software libre con licencia [GPL-3.0-or-later](LICENSE).

La tipografía musical es [Bravura](https://github.com/steinbergmedia/bravura), con licencia SIL OFL (ver `data/fonts`). Guitar Pro es una marca de Arobas Music; este proyecto no tiene relación con ellos.
