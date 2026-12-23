#include "formats.h"
#include "volcado.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <cstdio>
QByteArray dumpJson(const Score &);
#include <QStringList>
int main(int c, char **v) { // readertest entrada salida
    QDir in(v[1]), out(v[2]); int ok = 0, bad = 0, rt = 0, mute = 0;
    for (auto &f : in.entryInfoList(QDir::Files, QDir::Name)) {
        try { Score s = loadScore(f.filePath()); QByteArray a = dumpJson(s); QFile o(out.filePath(f.fileName() + ".json")); if (!o.open(QIODevice::WriteOnly)) return 2; o.write(a); ++ok;
            if (f.suffix().startsWith("gp") && f.suffix().size() == 3 && f.suffix() != "gpx") { bool odd = !s.tracks.isEmpty(); for (auto &t : s.tracks) odd &= t.pan < .2 || t.volume < .15; mute += odd; }
            QString p = out.filePath(f.fileName() + ".rt.gp"); saveGp(s, p); Score s2 = loadScore(p); if (dumpJson(s2) != a) { printf("IDA Y VUELTA distinta: %s\n", qPrintable(f.fileName())); ++rt; }
            else { const auto x = full(s), y = full(s2); if (x != y) { ++rt; int i = 0; while (i < x.size() && i < y.size() && x[i] == y[i]) ++i; printf("CAMPOS %s\n   antes   %s\n   después %s\n", qPrintable(f.fileName()), qPrintable(x.value(i)), qPrintable(y.value(i))); } }
        } catch (FormatError &e) { printf("ERROR %s: %s\n", qPrintable(f.fileName()), qPrintable(e.what)); ++bad; }
    }
    fflush(stdout); printf("leídos %d, con error %d, ida y vuelta distinta %d\n", ok, bad, rt);
    if (mute) printf("OJO: %d archivos GP3-GP5 con volumen o paneo sospechoso\n", mute);
    return bad || rt;
}
