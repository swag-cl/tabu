// Contenedores: ZIP (GP7/GP8) y BCFZ/BCFS (GP6).
#include "formats.h"
#include <QtEndian>
#include <zlib.h>
static constexpr qint64 kMax = 256 * 1024 * 1024;  // tope contra archivos maliciosos

static quint32 u32(const QByteArray &d, qint64 o) { if (o < 0 || o + 4 > d.size()) throw FormatError{"Archivo truncado"}; return qFromLittleEndian<quint32>(d.constData() + o); }
static quint16 u16(const QByteArray &d, qint64 o) { if (o < 0 || o + 2 > d.size()) throw FormatError{"Archivo truncado"}; return qFromLittleEndian<quint16>(d.constData() + o); }

FileMap unzip(const QByteArray &d) {
    qint64 e = -1;
    for (qint64 i = d.size() - 22; i >= 0 && i > d.size() - 66000; --i) if (u32(d, i) == 0x06054b50) { e = i; break; }
    if (e < 0) throw FormatError{"El contenedor ZIP está dañado"};
    int n = u16(d, e + 10); qint64 p = u32(d, e + 16); FileMap out; qint64 total = 0;
    for (int i = 0; i < n; ++i) {
        if (u32(d, p) != 0x02014b50) throw FormatError{"El índice del ZIP está dañado"};
        int method = u16(d, p + 10); qint64 cs = u32(d, p + 20), us = u32(d, p + 24);
        int nl = u16(d, p + 28), xl = u16(d, p + 30), cl = u16(d, p + 32); qint64 lo = u32(d, p + 42);
        QString name = QString::fromUtf8(d.mid(p + 46, nl)); p += 46 + nl + xl + cl;
        if (name.endsWith('/')) continue;
        qint64 off = lo + 30 + u16(d, lo + 26) + u16(d, lo + 28);
        if (off + cs > d.size() || (total += us) > kMax) throw FormatError{"El ZIP declara tamaños inválidos"};
        if (method == 0) { out[name] = d.mid(off, cs); continue; }
        if (method != 8) throw FormatError{"Compresión ZIP no soportada"};
        QByteArray o(us, 0); z_stream z{}; inflateInit2(&z, -15);
        z.next_in = (Bytef *)d.constData() + off; z.avail_in = cs; z.next_out = (Bytef *)o.data(); z.avail_out = us;
        int r = inflate(&z, Z_FINISH); inflateEnd(&z);
        if (r != Z_STREAM_END) throw FormatError{"No se pudo descomprimir " + name};
        out[name] = o;
    }
    return out;
}

QByteArray zip(const FileMap &files) {
    QByteArray out, dir; int n = 0;
    auto p16 = [](QByteArray &b, quint16 v) { v = qToLittleEndian(v); b.append((char *)&v, 2); };
    auto p32 = [](QByteArray &b, quint32 v) { v = qToLittleEndian(v); b.append((char *)&v, 4); };
    for (auto it = files.begin(); it != files.end(); ++it, ++n) {
        QByteArray name = it.key().toUtf8(); const QByteArray &d = it.value();
        QByteArray c(compressBound(d.size()) + 16, 0); z_stream z{};
        deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
        z.next_in = (Bytef *)d.constData(); z.avail_in = d.size(); z.next_out = (Bytef *)c.data(); z.avail_out = c.size();
        deflate(&z, Z_FINISH); c.resize(z.total_out); deflateEnd(&z);
        quint32 crc = crc32(0, (const Bytef *)d.constData(), d.size()), off = out.size();
        auto common = [&](QByteArray &b) { p16(b, 20); p16(b, 0x0800); p16(b, 8); p16(b, 0); p16(b, 0x5A21); p32(b, crc); p32(b, c.size()); p32(b, d.size()); p16(b, name.size()); p16(b, 0); };
        p32(out, 0x04034b50); common(out); out += name; out += c;
        p32(dir, 0x02014b50); p16(dir, 20); common(dir); p16(dir, 0); p16(dir, 0); p16(dir, 0); p32(dir, 0); p32(dir, off); dir += name;
    }
    quint32 at = out.size(); out += dir;
    p32(out, 0x06054b50); p16(out, 0); p16(out, 0); p16(out, n); p16(out, n); p32(out, dir.size()); p32(out, at); p16(out, 0);
    return out;
}

FileMap readGpx(const QByteArray &in) {
    QByteArray d;
    if (in.startsWith("BCFZ")) {
        qint64 want = u32(in, 4), bit = 64, end = in.size() * 8LL;
        if (want > kMax) throw FormatError{"El contenedor GPX declara un tamaño inválido"};
        auto b1 = [&] { int v = (quint8(in[bit >> 3]) >> (7 - (bit & 7))) & 1; ++bit; return v; };
        auto be = [&](int n) { int v = 0; while (n--) v = v << 1 | b1(); return v; };
        auto le = [&](int n) { int v = 0; for (int i = 0; i < n; ++i) v |= b1() << i; return v; };
        d.reserve(want);
        while (d.size() < want && bit + 1 < end) {
            if (b1()) {
                if (bit + 4 > end) break; int w = be(4); if (bit + 2 * w > end) break;
                int off = le(w), len = qMin(le(w), off); qint64 s = d.size() - off;
                if (s < 0) throw FormatError{"El contenedor GPX está dañado"};
                d.append(QByteArray(d.constData() + s, len));
            } else {
                if (bit + 2 > end) break; int len = le(2);
                for (int i = 0; i < len && bit + 8 <= end; ++i) d.append(char(be(8)));
            }
        }
        d = d.mid(4);
    } else d = in.mid(4);
    FileMap out; const qint64 S = 0x1000; qint64 o = S;
    while (o + 0x98 <= d.size()) {
        if (u32(d, o) == 2) {
            QByteArray nm = d.mid(o + 4, 127); int z = nm.indexOf('\0'); if (z >= 0) nm.truncate(z);
            qint64 size = u32(d, o + 0x8c), at = o; QByteArray f;
            for (int i = 0;; ++i) {
                qint64 pp = at + 0x94 + 4 * i; if (pp + 4 > d.size()) break; qint64 sec = u32(d, pp); if (!sec) break;
                if (sec * S >= d.size()) throw FormatError{"El contenedor GPX apunta fuera del archivo"};
                o = qMax(o, sec * S); if (f.size() < size) f += d.mid(sec * S, S);
            }
            out[QString::fromUtf8(nm)] = f.left(size);
        }
        o += S;
    }
    return out;
}
