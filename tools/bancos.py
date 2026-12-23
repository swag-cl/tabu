#!/usr/bin/env python3
"""Prepara los bancos libres de FreePats para Tabú.

Uso: bancos.py banco entrada.sf2 carpeta_de_salida

Cambios respecto del original: recorta la cola inaudible de cada muestra, agrega
variantes (palm mute, nota muerta, armónico y ligado) como presets 1 a 4, extiende
las notas de los extremos y, en la batería, usa el mapa General MIDI.
El resultado se comprime con xz (filtro delta para audio de 16 bits).
"""
import hashlib, struct, subprocess, sys
from pathlib import Path
import numpy as np

CC0 = "CC0 1.0"
BANCOS = {  # nombre, autoría, licencia
    "directa": ("Guitarra eléctrica directa FSBS", "FreePats (roberto@zenvoid.org)", CC0),
    "limpia": ("Guitarra eléctrica limpia FSBS", "FreePats (roberto@zenvoid.org)", CC0),
    "jazz": ("Guitarra de jazz FSBS", "FreePats (roberto@zenvoid.org)", CC0),
    "clasica": ("Guitarra clásica española", "FreePats (roberto@zenvoid.org)", CC0),
    "bajo-dedos": ("Bajo eléctrico con dedos YR", "Andrea Biasior, FreePats", CC0),
    "bajo-pua": ("Bajo eléctrico con púa YR", "Andrea Biasior, FreePats", CC0),
    "piano-vertical": ("Piano vertical KW", "Gonzalo y Roberto, FreePats", CC0),
    "piano-cola": ("Piano de cola Salamander", "Alexander Holm, FreePats", "CC BY 3.0"),
    "bateria": ("Batería MuldjordKit", "Lars Muldjord, FreePats", "CC BY 4.0"),
}
# Tecla del MuldjordKit de FreePats que suena en cada tecla de General MIDI
BATERIA = {35: 48, 36: 49, 38: 50, 40: 51, 42: 52, 44: 52, 46: 53, 51: 54, 53: 55, 59: 56, 49: 58, 57: 59, 52: 60, 50: 61, 48: 61, 47: 62, 45: 63, 43: 64, 41: 64}
KEY, VEL, SAMPLE, ROOT, INST, EXCL = 43, 44, 53, 58, 41, 57
# Generadores que se suman al instrumento: 8 filtro, 34 ataque, 36 caída, 37 nivel sostenido
VARIANTES = [("Normal", []), ("Palm mute", [(8, -3300), (36, 12600), (37, 1000)]), ("Muerta", [(8, -2700), (36, 8700), (37, 1000)]), ("Armonico", []), ("Ligado", [(34, 3600)])]


def leer(ruta):
    f = Path(ruta).read_bytes()
    pos, ch = 12, {}
    while pos + 8 <= len(f):
        n = struct.unpack("<I", f[pos + 4:pos + 8])[0]
        if f[pos:pos + 4] == b"LIST":
            q = pos + 12
            while q + 8 <= pos + 8 + n:
                m = struct.unpack("<I", f[q + 4:q + 8])[0]
                ch[f[q:q + 4].decode()] = memoryview(f)[q + 8:q + 8 + m]
                q += 8 + m + (m & 1)
        pos += 8 + n + (n & 1)
    assert len(ch["inst"]) == 44, "se espera un solo instrumento"
    pcm = np.frombuffer(ch["smpl"], "<i2")
    muestras = []
    for i in range(0, len(ch["shdr"]) - 46, 46):
        r = struct.unpack("<20s5IBbHH", ch["shdr"][i:i + 46])
        muestras.append(dict(nombre=r[0].split(b"\0")[0], pcm=pcm[r[1]:r[2]], frec=r[5], nota=r[6], afin=r[7], par=r[8], tipo=r[9]))
    bolsas = [struct.unpack("<H", ch["ibag"][i:i + 2])[0] for i in range(0, len(ch["ibag"]), 4)]
    gens = [struct.unpack("<HH", ch["igen"][i:i + 4]) for i in range(0, len(ch["igen"]), 4)]
    zonas = [gens[a:b] for a, b in zip(bolsas, bolsas[1:])]
    comun = zonas.pop(0) if not any(o == SAMPLE for o, _ in zonas[0]) else []
    return muestras, comun, zonas


def recortar(ms):
    """Corta donde el sonido ya no se oye (−60 dB del máximo), con una bajada suave. Los pares estéreo quedan iguales."""
    def fin(m):
        v = m["frec"] // 50
        x = m["pcm"][:len(m["pcm"]) // v * v].astype(np.float32).reshape(-1, v)
        r = np.sqrt((x * x).mean(1))
        util = np.nonzero(r > max(r.max() / 1000, 3.3))[0] if len(r) else []
        return min(len(m["pcm"]), (int(util[-1]) + 5) * v if len(util) else len(m["pcm"]), 12 * m["frec"])
    f = [fin(m) for m in ms]
    for i, m in enumerate(ms):
        n = max(f[i], f[m["par"]]) if m["tipo"] in (2, 4) else f[i]
        n = min(n, len(m["pcm"]))
        if n < len(m["pcm"]):
            x = m["pcm"][:n].astype(np.float32)
            k = min(n, m["frec"] // 5)
            x[-k:] *= np.cos(np.linspace(0, np.pi / 2, k)) ** 2
            m["pcm"] = np.round(x).astype("<i2")


def preparar(banco, comun, zonas):
    def val(z, op):
        return next((v for o, v in z if o == op), None)
    if banco == "bateria":
        out = []
        for gm, de in BATERIA.items():
            for z in zonas:
                if val(z, KEY) == de | de << 8:
                    n = [(KEY, gm | gm << 8)] + [g for g in z if g[0] not in (KEY, SAMPLE)] + [(ROOT, gm)]
                    out.append(n + ([(EXCL, 1)] if gm in (42, 44, 46) else []) + [z[-1]])
        return out
    if banco == "piano-cola":  # 8 de las 16 intensidades: la mitad de memoria
        rangos = sorted({val(z, VEL) for z in zonas}, key=lambda v: v & 255)
        nuevo = {}
        for i in range(1, len(rangos), 2):
            nuevo[rangos[i]] = (rangos[i - 1] & 255 if i > 1 else 0) | (rangos[i] >> 8) << 8
        zonas = [[(o, nuevo[v]) if o == VEL else (o, v) for o, v in z] for z in zonas if val(z, VEL) in nuevo]
    lo = min(val(z, KEY) & 255 for z in zonas)
    hi = max(val(z, KEY) >> 8 for z in zonas)
    def ext(v):
        return (0 if v & 255 == lo else v & 255) | (127 if v >> 8 == hi else v >> 8) << 8
    return [[(o, ext(v)) if o == KEY else (o, v) for o, v in z] for z in zonas]


def escribir(ruta, banco, ms, comun, zonas):
    usados = sorted({z[-1][1] for z in zonas})
    nuevo = {v: i for i, v in enumerate(usados)}
    def trozo(t, d):
        return t.encode() + struct.pack("<I", len(d)) + d + b"\0" * (len(d) & 1)
    def nom(s):
        return (s if isinstance(s, bytes) else s.encode("ascii", "replace"))[:19].ljust(20, b"\0")
    def texto(s):
        b = s.encode("latin1") + b"\0"
        return b + b"\0" * (len(b) & 1)
    smpl, shdr, pos = [], b"", 0
    for v in usados:
        m = ms[v]
        n = len(m["pcm"])
        estereo = m["tipo"] in (2, 4) and m["par"] in nuevo
        shdr += nom(m["nombre"]) + struct.pack("<5IBbHH", pos, pos + n, pos + 8, pos + n - 8, m["frec"], m["nota"], m["afin"], nuevo[m["par"]] if estereo else 0, m["tipo"] if estereo else 1)
        smpl += [m["pcm"].tobytes(), bytes(92)]
        pos += n + 46
    shdr += nom("EOS") + bytes(26)
    ibag, igen = [], b""
    for z in ([comun] if comun else []) + zonas:
        ibag.append(len(igen) // 4)
        igen += b"".join(struct.pack("<HH", o, nuevo[v] if o == SAMPLE else v & 0xFFFF) for o, v in z)
    ibag.append(len(igen) // 4)
    assert len(igen) // 4 < 65536
    variantes = VARIANTES if "guitarra" in BANCOS[banco][0].lower() or banco.startswith("bajo") else VARIANTES[:1]
    phdr, pbag, pgen = b"", b"", b""
    for i, (n, g) in enumerate(variantes):
        phdr += nom(n) + struct.pack("<HHHIII", i, 0, i, 0, 0, 0)
        pbag += struct.pack("<HH", len(pgen) // 4, 0)
        pgen += b"".join(struct.pack("<Hh", o, v) for o, v in g) + struct.pack("<HH", INST, 0)
    phdr += nom("EOP") + struct.pack("<HHHIII", 0, 0, len(variantes), 0, 0, 0)
    pbag += struct.pack("<HH", len(pgen) // 4, 0)
    nombre, autor, lic = BANCOS[banco]
    info = b"INFO" + trozo("ifil", struct.pack("<HH", 2, 1)) + trozo("isng", b"EMU8000\0") + trozo("INAM", texto(nombre)) + trozo("ICOP", texto(f"{autor}. {lic}")) + trozo("ICMT", texto("Origen: https://freepats.zenvoid.org/ Modificado para Tabu: colas recortadas y variantes agregadas."))
    pdta = b"pdta" + trozo("phdr", phdr) + trozo("pbag", pbag) + trozo("pmod", bytes(10)) + trozo("pgen", pgen + bytes(4)) + trozo("inst", nom("tabu") + struct.pack("<H", 0) + nom("EOI") + struct.pack("<H", len(ibag) - 1))
    pdta += trozo("ibag", b"".join(struct.pack("<HH", b, 0) for b in ibag)) + trozo("imod", bytes(10)) + trozo("igen", igen + bytes(4)) + trozo("shdr", shdr)
    cuerpo = b"sfbk" + trozo("LIST", info) + trozo("LIST", b"sdta" + trozo("smpl", b"".join(smpl))) + trozo("LIST", pdta)
    ruta.write_bytes(trozo("RIFF", cuerpo))


if __name__ == "__main__":
    banco, entrada, salida = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    ms, comun, zonas = leer(entrada)
    zonas = preparar(banco, comun, zonas)
    recortar(ms)
    sf2 = salida / f"{banco}.sf2"
    escribir(sf2, banco, ms, comun, zonas)
    subprocess.run(["xz", "-k", "-f", "-T2", "--format=xz", "--check=crc64", "--delta=dist=2", "--lzma2=preset=6,lc=0,lp=1,pb=1", str(sf2)], check=True)
    xz = Path(str(sf2) + ".xz")
    print(f'{banco} {sf2.stat().st_size} {xz.stat().st_size} {hashlib.sha256(xz.read_bytes()).hexdigest()}')
