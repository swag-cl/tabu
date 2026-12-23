// Baja un banco libre de verdad, lo instala y comprueba que una descarga dañada se rechace. Uso: prueba-libres [banco]
#include "freebanks.h"
#include "rse.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
int main(int c, char **v) {
    QCoreApplication a(c, v); QTemporaryDir t; int fails = 0; auto check = [&](bool ok, const char *w) { printf("%s %s\n", ok ? "bien " : "FALLA", w); fails += !ok; }; const QString dir = t.filePath("cárpeta ñandú"); qputenv("TABU_LIBRES", dir.toLocal8Bit()); if (freeDir() != dir) { qputenv("TABU_LIBRES", t.filePath("libres").toLocal8Bit()); }
    const FreeBank *b = nullptr; for (auto &x : freeBanks()) if (x.id == (c > 1 ? v[1] : "bajo-pua")) b = &x; if (!b) return 2; QString e; double last = 0; bool up = true;
    { QFile f(t.filePath("mala.xz")); check(f.open(QIODevice::WriteOnly) && f.write("no soy un banco") > 0, "archivo de prueba"); } check(!freeInstall(*b, t.filePath("mala.xz"), &e) && !b->installed() && !e.isEmpty(), "rechaza una descarga alterada"); e.clear();
    check(!freeDownload(*b, [](double) { return false; }, &e) || b->installed(), "se puede cancelar"); QFile::remove(b->path()); e.clear();
    check(freeDownload(*b, [&](double p) { up &= p >= last && p <= 1; last = p; return true; }, &e) && b->installed(), qPrintable("descarga e instala " + e)); check(up && last > 0, "avance creciente"); rseBanks(true); const auto *r = rseFind("libre-" + b->id); check(r && rseSoundfont(*r, &e) == b->path(), "queda disponible para el motor"); printf("%d fallas\n", fails); return fails > 0;
}
