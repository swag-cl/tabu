# Sonidos libres

Tabú puede bajar estos instrumentos desde **Sonido → Descargar sonidos libres…** o con `tabu --bajar-libres`. Vienen del proyecto [FreePats](https://freepats.zenvoid.org/).

| Banco | Se usa en | Autoría | Licencia | Descarga | En el disco |
|---|---|---|---|---|---|
| `directa` · Guitarra eléctrica directa | Distorsión y overdrive | FreePats | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | 30 MB | 113 MB |
| `limpia` · Guitarra eléctrica limpia | Guitarra limpia | FreePats | CC0 1.0 | 64 MB | 227 MB |
| `jazz` · Guitarra de jazz | Guitarra de jazz | FreePats | CC0 1.0 | 33 MB | 213 MB |
| `clasica` · Guitarra clásica española | Guitarra de nylon | FreePats | CC0 1.0 | 7 MB | 18 MB |
| `bajo-dedos` · Bajo con dedos | Bajo eléctrico | Andrea Biasior, FreePats | CC0 1.0 | 2 MB | 4 MB |
| `bajo-pua` · Bajo con púa | Bajo con púa | Andrea Biasior, FreePats | CC0 1.0 | 2 MB | 4 MB |
| `bateria` · Batería MuldjordKit | Batería | Lars Muldjord ([muldjord.com](https://www.muldjord.com)), versión de FreePats | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | 43 MB | 167 MB |
| `piano-cola` · Piano de cola Salamander | Piano | Alexander Holm, versión de FreePats | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | 90 MB | 452 MB |
| `piano-vertical` · Piano vertical | Piano | Gonzalo y Roberto, FreePats | CC0 1.0 | 18 MB | 57 MB |

## Cambios respecto de los originales

Los hace [`tools/bancos.py`](../tools/bancos.py):

- se recorta la cola inaudible de cada muestra;
- las guitarras y los bajos traen variantes derivadas para palm mute, nota muerta y ligado (no son tomas grabadas aparte);
- la batería usa el mapa General MIDI; la percusión menor, que no trae, suena con el banco general;
- el piano de cola usa 8 de sus 16 intensidades, para ocupar menos memoria.

## General MIDI

El resto de los instrumentos suena con FluidR3 GM, de Frank Wen (licencia MIT). En Linux es el paquete `fluid-soundfont-gm`; en Windows viene con el instalador.
