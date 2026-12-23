// Dibuja partituras a PNG y verifica reproducción sin abrir la interfaz.
#include "engine.h"
#include "formats.h"
#include "layout.h"
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <cstdio>
int main(int c, char **v) {  // lamina archivo salida.png [pista|-1] [página] | lamina --todos carpeta
    qputenv("QT_QPA_PLATFORM", "offscreen"); QGuiApplication a(c, v); loadMusicFont();
    auto opts = [](const Score &s, int t) { LayoutOptions o; if (t < 0) for (int i = 0; i < s.tracks.size(); ++i) o.tracks << i; else o.tracks << qMin(t, int(s.tracks.size()) - 1); return o; };
    if (QString(v[1]) == "--todos") { int n = 0; qint64 worst = 0; QString w; for (int i = 2; i < c; ++i) { Score s = loadScore(v[i]); QElapsedTimer t; t.start(); auto l = engrave(s, opts(s, -1)); auto p = perform(s); if (t.elapsed() > worst) { worst = t.elapsed(); w = v[i]; } for (auto &x : l.beats) if (!qIsFinite(x.x)) printf("posición inválida en %s\n", v[i]); if (p.events.empty() && 0) printf("sin eventos %s\n", v[i]); ++n; } printf("%d grabadas; la más lenta %lld ms: %s\n", n, worst, qPrintable(w)); return 0; }
    Score s = loadScore(v[1]); int t = c > 3 ? atoi(v[3]) : 0, pg = c > 4 ? atoi(v[4]) : 0; auto l = engrave(s, opts(s, t)); QRectF r = l.pages[qMin(pg, int(l.pages.size()) - 1)]; QImage im((r.size() * 1.4).toSize(), QImage::Format_RGB32); im.fill(Qt::white); QPainter p(&im); p.setRenderHint(QPainter::Antialiasing); p.scale(1.4, 1.4); p.translate(-r.topLeft()); paintItems(p, l.header, paperInks()); for (auto &y : l.systems) paintItems(p, y.items, paperInks()); p.end(); im.save(v[2]);
    auto pf = perform(s); printf("%lld páginas, %zu eventos, %.1f s, %zu canales\n", (long long)l.pages.size(), pf.events.size(), pf.seconds(0, pf.length), pf.chans.size());
}
