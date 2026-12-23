// Comprueba sin parlantes que la grabación suena donde corresponde, a velocidad normal y cambiada.
#include "engine.h"
#include "formats.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
int main(int c, char **v) {
    QCoreApplication a(c, v); Score s = loadScore(v[1]); for (auto &t : s.tracks) t.mute = true; auto p = std::make_shared<Pcm>(); p->l.assign(Pcm::rate * 400, 0); p->r = p->l; Performance pf = perform(s); const SyncMap m = syncMap(s, pf); int fail = 0;
    printf("largo según la grabación: %.2f s, según el tempo escrito: %.2f s\n", m.sec(pf.length) - m.sec(0), pf.seconds(0, pf.length));
    // Un tono corto en el inicio exacto de cada compás, según el mapa
    QList<double> at; for (auto &o : pf.order) { const double q = m.sec(o.start); if (q < 1 || q > 60) continue; at << q; for (int i = 0; i < 1200; ++i) p->l[size_t(q * Pcm::rate) + i] = p->r[size_t(q * Pcm::rate) + i] = float(.8 * std::sin(2 * M_PI * 1000 * i / Pcm::rate)); }
    for (double sp : {1.0, .5, .8, 1.5}) { Engine e(true); e.setAudio(p); e.load(s); e.mix(s); e.speed = sp; const double from = m.tick(at[1] - .25); e.play(from); double worst = 0, peak = 0, peakAt = 0, gap = 1; int hits = 0; float l[64], r[64]; auto close = [&] { if (peak <= .1) return; double d = 1e9; for (double x : at) d = std::min(d, std::abs(x + .0125 - peakAt)); worst = std::max(worst, d / sp); ++hits; peak = 0; };
        for (qint64 n = 0; n < Pcm::rate * 20; n += 64) { const double tk = e.tick(); e.render(l, r, 64); float pk = 0; for (float x : l) pk = std::max(pk, std::abs(x)); if (pk > .1) { gap = 0; if (pk > peak) { peak = pk; peakAt = m.sec(tk); } } else if ((gap += 64.0 / Pcm::rate) > .15) close(); }  // compara el centro de cada golpe
        printf("velocidad %.0f %%: %d compases, desfase máximo %.1f ms\n", sp * 100, hits, worst * 1000); if (!hits || worst > .035) ++fail; }
    return fail;
}
