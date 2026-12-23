# Tabú

Editor de tablaturas nativo para Linux y Windows. Abre archivos de Guitar Pro (`.gp`, `.gpx`, `.gp5`, `.gp4` y `.gp3`), los edita, los reproduce y guarda en `.gp`.

Está hecho en C++ con Qt 6. Lo que hace y lo que falta está en [docs/INVENTARIO.md](docs/INVENTARIO.md).

![Tabú con la pedalera abierta](docs/captura.png)

## Instalar en Windows

Descarga `Tabu-…-Windows.exe` desde [la última versión](https://github.com/swag-cl/tabu/releases/latest) y ábrelo. Sirve para Windows 10 y 11 de 64 bits, y no necesita permisos de administrador.

El instalador no está firmado, así que Windows puede mostrar «Windows protegió su PC»: elige **Más información → Ejecutar de todas formas**. Si quieres comprobar la descarga, compara su SHA-256 con `SHA256.txt`.

## Instalar en Fedora

```sh
git clone https://github.com/swag-cl/tabu.git
cd tabu
./install.sh
```

El script instala lo necesario con `dnf` (pide tu contraseña), compila Tabú y lo deja en `~/.local`, con su entrada en el menú de aplicaciones. Para quitarlo: `./install.sh --quitar`.

Con `./install.sh --con-sonidos` baja de inmediato los sonidos libres recomendados.

## Sonidos

En el panel derecho, pestaña **Pista**, eliges el **Instrumento** y el **Banco de sonido** con que suena. «Automático» usa el mejor que tengas instalado.

- **Sonidos libres:** guitarras, bajos, batería y pianos grabados, del proyecto FreePats. Se bajan desde **Sonido → Descargar sonidos libres…**. Autoría y licencias en [docs/SONIDOS.md](docs/SONIDOS.md).
- **Bancos RSE de Guitar Pro 5:** ver más abajo.
- **General MIDI:** para todo lo demás.

## Compilar a mano

```sh
sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel zlib-devel xz-devel \
  fluidsynth-devel rubberband-devel fluid-soundfont-gm ffmpeg-free innoextract
cmake -G Ninja -B build
ninja -C build
./build/tabu
```

`ffmpeg` se usa solo para leer grabaciones y para exportar en MP3, FLAC u OGG.

## Bancos RSE de Guitar Pro 5

Tabú los descarga del servidor de Arobas Music:

```sh
sudo dnf install innoextract   # en Windows ya viene incluido
tabu --bajar-rse
```

Si ya tienes los instaladores (`RSE_GUITARS.exe` y similares), usa **Sonido → Importar bancos RSE…** o `tabu --importar-rse archivos…`. Se abren sin ejecutarlos. Quedan en `~/.local/share/tabu/tabu/rse`, con una copia lista para tocar en `~/.cache/tabu/tabu/rse`. Son sonidos propietarios de Arobas Music: no se incluyen en este repositorio (`data/sounds/` está en `.gitignore`) ni dentro de las canciones que guardas.

## Pruebas

```sh
./build/prueba-lectura carpeta_con_tablaturas carpeta_de_salida   # leer, guardar y volver a leer
./build/prueba-audio tablatura_con_audio.gp                       # sincronía con la grabación
TABU_RSE=carpeta_con_bancos ./build/prueba-rse                    # afinación y volumen de los bancos RSE
./build/prueba-libres                                             # baja e instala un sonido libre
./build/prueba-efectos                                            # estabilidad y consumo de los efectos
QT_QPA_PLATFORM=offscreen ./build/prueba-azar 1 40                # acciones al azar durante 40 s
```

## Licencia y créditos

Tabú es software libre con licencia [GPL-3.0-or-later](LICENSE).

La tipografía musical es [Bravura](https://github.com/steinbergmedia/bravura), con licencia SIL OFL (ver `data/fonts`). Guitar Pro es una marca de Arobas Music; este proyecto no tiene relación con ellos.
