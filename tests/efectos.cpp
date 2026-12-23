// Efectos: que no revienten con ninguna perilla, que el nivel sea razonable y que alcancen a calcularse a tiempo.
#include "effects.h"
#include <QElapsedTimer>
#include <cmath>
#include <cstdio>
#include <random>
static constexpr int R = 48000;
struct Sig { std::vector<float> l, r; };
static Sig pluck(double level) {  // cuerdas pulsadas: un acorde y luego notas sueltas
    Sig s; s.l.assign(R * 4, 0.f); std::mt19937 g(7); std::uniform_real_distribution<float> u(-1, 1);
    auto note = [&](double at, double hz) { const int n = int(R / hz); std::vector<float> d(n); for (auto &x : d) x = u(g); float z = 0; for (int i = 0, k = int(at * R); k < int(s.l.size()); ++i, ++k) { float &x = d[i % n], y = x; x = z = .996f * (.5f * y + .5f * z); s.l[k] += y * .3f; } };
    for (double f : {82.4, 123.5, 164.8, 207.7, 246.9, 329.6}) note(0, f); for (int i = 0; i < 6; ++i) note(1.5 + i * .3, 196 * std::pow(2, i * 2 / 12.0));
    double e = 0; for (float x : s.l) e += x * x; const float k = float(level / std::sqrt(e / s.l.size())); for (float &x : s.l) x *= k; s.r = s.l; return s;
}
static double rms(const Sig &s) { double e = 0; for (size_t i = 0; i < s.l.size(); ++i) e += s.l[i] * s.l[i] + s.r[i] * s.r[i]; return std::sqrt(e / s.l.size() / 2); }
static bool run(FxChain &c, Sig &s, float *peak) { bool ok = true; for (size_t i = 0; i + 64 <= s.l.size(); i += 64) c.run(&s.l[i], &s.r[i], 64); for (size_t i = 0; i < s.l.size(); ++i) { ok &= std::isfinite(s.l[i]) && std::isfinite(s.r[i]); *peak = std::max({*peak, std::abs(s.l[i]), std::abs(s.r[i])}); } return ok; }
int main(int argc, char **) {  // con un argumento cualquiera no exige rapidez (equipos compartidos)
    const bool slow = argc > 1;
    int fails = 0; const Sig in = pluck(.06); const double base = rms(in); printf("%-26s %8s %7s %8s\n", "efecto", "nivel", "pico", "CPU");
    auto test = [&](const QString &name, const QList<Fx> &c, bool level) { Sig s = in; FxChain ch(c); float pk = 0; QElapsedTimer t; t.start(); const bool ok = run(ch, s, &pk); const double cpu = t.nsecsElapsed() / 4e9 * 100, db = 20 * std::log10(rms(s) / base + 1e-9); const bool bad = !ok || (level && (db < -9 || db > 9)) || (!slow && cpu > 6); printf("%-26s %+6.1f dB %6.2f %6.2f %%%s\n", qPrintable(name), db, pk, cpu, bad ? "  <<<" : ""); fails += bad; };
    for (auto &d : fxCatalog()) test(d.name, {makeFx(d.id)}, true);
    printf("\n"); for (auto &p : fxPresets()) test(p.name, p.chain, true);
    std::mt19937 g(3); std::uniform_real_distribution<double> u(0, 1); int n = 0;
    for (auto &d : fxCatalog()) for (int k = 0; k < 24; ++k) { Fx f = makeFx(d.id); for (auto &v : f.p) v = k == 0 ? 0 : k == 1 ? 1 : u(g); Sig s = in; s.l.resize(R); s.r.resize(R); if (k % 5 == 4) for (size_t i = 0; i < s.l.size(); ++i) s.l[i] = s.r[i] = s.l[i] * 12; FxChain ch({f}); float pk = 0; bool ok = run(ch, s, &pk); for (auto &v : f.p) v = u(g); ch.update({f}); ok &= run(ch, s, &pk); { Sig z; z.l.assign(R * 2, 0.f); z.r = z.l; float q = 0; const bool delay = d.kind == FxKind::Delay || d.kind == FxKind::TapeDelay || d.group.startsWith("Retardo"); ok &= run(ch, z, &q); if (!delay && std::abs(z.l.back()) > .01) ok = false; } ++n; if (!ok || (pk > 60 && d.group != "Ecualización")) { ++fails; printf("%s inestable (pico %.1f):", qPrintable(d.name), pk); for (double v : f.p) printf(" %.2f", v); printf("\n"); } }
    // El silencio tiene que volver a ser silencio.
    for (auto &d : fxCatalog()) { FxChain ch({makeFx(d.id)}); Sig s = in; float pk = 0; run(ch, s, &pk); for (int k = 0; k < 6; ++k) { std::fill(s.l.begin(), s.l.end(), 0.f); s.r = s.l; pk = 0; run(ch, s, &pk); } if (pk > 1e-3) { ++fails; printf("%s sigue sonando en silencio: %g\n", qPrintable(d.name), pk); } }
    // El ecualizador en el centro no cambia nada.
    for (double v : trackEqCurve(QList<double>(9, .5), {50, 200, 1000, 5000, 15000})) if (std::abs(v) > .01) { ++fails; printf("ecualizador plano: %.2f dB\n", v); }
    printf("%d combinaciones al azar, %d fallas\n", n, fails); return fails > 0;
}
