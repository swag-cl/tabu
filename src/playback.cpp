#include "playback.h"
#include "rse.h"
#include <QHash>
#include <algorithm>
#include <cmath>

// Orden de lectura. Reglas del manual de GP8: los cierres pueden anidarse o compartir apertura,
// las casillas se eligen por pasada, y tras un D.C./D.S. ya no se repite.
QList<int> unroll(const Score &s) {
    const int n = s.bars.size(); struct Group { int start; QList<int> ends; int last = 1; bool alt = false; }; QList<Group> gs; QList<int> stack, of(n, -1), mask(n, 0);
    for (int i = 0; i < n; ++i) {
        const auto &b = s.bars[i];
        if (b.repeatStart) { if (!stack.isEmpty() && !gs[stack.last()].ends.isEmpty()) stack.removeLast(); gs << Group{i, {}}; stack << gs.size() - 1; }
        else if (stack.isEmpty()) { gs << Group{i, {}}; stack << gs.size() - 1; }
        const int g = stack.last(); of[i] = g; mask[i] = b.endings;
        if (!b.endings && i && of[i - 1] == g && mask[i - 1]) { bool closes = false; for (int k = i; k < n && !s.bars[k].repeatStart; ++k) if (s.bars[k].repeatEnd) { closes = true; break; } if (closes) mask[i] = mask[i - 1]; }  // la casilla se extiende hasta su cierre
        for (int k = 0; k < 8; ++k) if (mask[i] & 1 << k) { gs[g].last = qMax(gs[g].last, k + 1); gs[g].alt = true; }
        if (b.repeatEnd) { gs[g].ends << i; if (stack.size() > 1 && !(i + 1 < n && s.bars[i + 1].endings)) stack.removeLast(); }
    }
    auto target = [&](const QString &t) { for (int k = 0; k < n; ++k) if (s.bars[k].targets.contains(t)) return k; return -1; };
    bool back = false, alCoda = false, alDouble = false; for (auto &b : s.bars) for (auto &j : b.jumps) { back |= j != "DaCoda" && j != "DaDoubleCoda"; alCoda |= j.endsWith("AlCoda"); alDouble |= j.endsWith("AlDoubleCoda"); }
    QList<int> pass(gs.size(), 1), count(n, 0), out; QList<bool> used(n, false); bool jumped = false, coda = !back, dcoda = !back; int prev = -1;
    for (int i = 0; i < n && out.size() < 20000;) {
        const auto &b = s.bars[i]; const int g = of[i];
        if (i == gs[g].start && prev != -2 && !jumped) { pass[g] = 1; for (int e : gs[g].ends) count[e] = 0; }
        const int p = jumped ? gs[g].last : pass[g]; prev = i;
        auto again = [&] { return !jumped && b.repeatEnd && (gs[g].alt ? pass[g] < qMax(gs[g].last, b.repeatEnd) : count[i] < b.repeatEnd - 1); };
        if (mask[i] && !gs[g].ends.isEmpty() && !(mask[i] & 1 << (p - 1))) {  // casilla de otra pasada; su cierre vale si no queda una casilla para esta
            bool later = false; for (int k = i + 1; k < n && of[k] == g; ++k) later |= bool(mask[k] & 1 << (p - 1));
            if (!later && again()) { ++pass[g]; i = gs[g].start; prev = -2; } else ++i;
            continue;
        }
        out << i;
        if (jumped && b.targets.contains("Fine")) break;
        if (again()) { ++count[i]; ++pass[g]; for (int e : gs[g].ends) if (e < i) count[e] = 0; i = gs[g].start; prev = -2; continue; }
        bool lastPass = true; if (!jumped) for (int e : gs[g].ends) if (e >= i && (gs[g].alt ? pass[g] < gs[g].last : count[e] < s.bars[e].repeatEnd - 1)) lastPass = false;
        int to = -1; for (auto &j : b.jumps) {
            if (j == "DaCoda" || j == "DaDoubleCoda") { bool &on = j == "DaCoda" ? coda : dcoda; int t = target(j.mid(2)); if (on && t >= 0) { on = false; to = t; break; } continue; }
            if (used[i] || !lastPass) continue; int t = j.startsWith("DaCapo") ? (s.anacrusis && n > 1 ? 1 : 0) : target(j.startsWith("DaSegnoSegno") ? "SegnoSegno" : "Segno"); if (t < 0) continue;
            used[i] = true; jumped = true; coda = j.endsWith("AlCoda") || !alCoda; dcoda = j.endsWith("AlDoubleCoda") || !alDouble; to = t; break; }
        i = to >= 0 ? to : i + 1;
    }
    return out;
}
int Performance::at(double t) const { auto it = std::upper_bound(order.begin(), order.end(), t, [](double v, const Played &p) { return v < p.start; }); return qMax(0, int(it - order.begin()) - 1); }
double Performance::qpm(double t) const { double q = 120; for (auto &p : tempos) { if (p.tick > t + 1e-6) break; q = p.qpm; } return q; }
double Performance::seconds(double a, double b) const { double r = 0, q = qpm(a), t = a; for (auto &p : tempos) if (p.tick > a && p.tick < b) { r += (p.tick - t) / PPQ * 60 / q; t = p.tick; q = p.qpm; } return r + (b - t) / PPQ * 60 / q; }

// Swing: desplaza la segunda mitad de cada pulso.
static double feel(double t, const QString &f) {
    if (f == "NoTripletFeel") return t; double u = f.endsWith("16th") ? PPQ / 2 : PPQ, r = f.startsWith("Dotted") ? .75 : f.startsWith("Scottish") ? .25 : 2.0 / 3; double b = std::floor(t / u) * u, x = (t - b) / u; return b + u * (x < .5 ? x / .5 * r : r + (x - .5) / .5 * (1 - r));
}
int neighbor(int m, int key, int dir) { auto in = [&](int x) { const int root = ((key * 7) % 12 + 12) % 12, d = ((x - root) % 12 + 12) % 12; return d == 0 || d == 2 || d == 4 || d == 5 || d == 7 || d == 9 || d == 11; }; int x = m + dir; while (!in(x) && std::abs(x - m) < 3) x += dir; return x; }
Performance perform(const Score &s) {
    Performance P; double at = 0; const auto ord = unroll(s); for (int b : ord) { double l = s.barTicks(b); P.order.push_back({b, at, l}); at += l; } P.length = at;
    for (auto &p : P.order) { if (&p == &P.order[0] || true) { double q = 120; for (auto &t : s.tempos) if (t.bar < p.bar || (t.bar == p.bar && t.pos <= 0)) q = t.quarters(); if (P.tempos.empty() || P.tempos.back().qpm != q) P.tempos.push_back({p.start, q}); }
        for (int k = 0; k < s.tempos.size(); ++k) { auto &t = s.tempos[k]; double t0 = p.start + t.pos * p.len; if (t.bar == p.bar && t.pos > 0) P.tempos.push_back({t0, t.quarters()});
            if (t.linear && k + 1 < s.tempos.size()) { auto &n = s.tempos[k + 1]; auto absT = [&](const Tempo &z) { double x = 0; for (int q = 0; q < z.bar && q < s.bars.size(); ++q) x += s.barTicks(q); return x + z.pos * s.barTicks(z.bar); }; double a = absT(t), z = absT(n), b0 = 0; for (int q = 0; q < p.bar; ++q) b0 += s.barTicks(q); for (double x = std::ceil(b0 / 240) * 240; x < b0 + p.len; x += 240) if (x > a && x < z) P.tempos.push_back({p.start + x - b0, t.quarters() + (n.quarters() - t.quarters()) * (x - a) / (z - a)}); } } }
    std::stable_sort(P.tempos.begin(), P.tempos.end(), [](auto &a, auto &b) { return a.tick < b.tick; });
    // Calderón: el pulso donde cae se estira según su largo.
    for (auto &p : P.order) for (auto &f : s.bars[p.bar].fermatas) { const double a = p.start + qBound(0.0, PPQ * 4 * f.num / f.den, p.len - 60), b = qMin(a + PPQ, p.start + p.len), k = 1 / (1 + qBound(0.0, f.length, 1.0) * 1.5), qa = P.qpm(a), qb = P.qpm(b); std::vector<TempoPoint> t; for (auto &x : P.tempos) if (x.tick <= a && x.tick < a - 1e-6) t.push_back(x); t.push_back({a, qa * k}); for (auto &x : P.tempos) if (x.tick > a + 1e-6 && x.tick < b - 1e-6) t.push_back({x.tick, x.qpm * k}); t.push_back({b, qb}); for (auto &x : P.tempos) if (x.tick > b + 1e-6) t.push_back(x); P.tempos = t; }
    for (int ti = 0; ti < s.tracks.size(); ++ti) { const Track &t = s.tracks[ti];
        {   // Cambios de sonido, volumen y paneo a lo largo de la canción
            auto put = [&](double k, Ev::T ty, int a) { P.events.push_back({qMax(0.0, k), ty, quint16(P.chans.size()), qint16(a), 0, quint16(ti)}); }; int cur = -1; double val[2] = {-1, -1};
            for (auto &p : P.order) {
                QList<double> at{0}; for (auto &c : t.soundChanges) if (c.bar == p.bar && c.pos > 0 && c.pos < 1) at << c.pos; std::sort(at.begin(), at.end()); for (double x : at) if (const int k = t.soundAt(p.bar, x); k != cur) put(p.start + x * p.len - .04, Ev::Sound, cur = k);
                if (t.mixChanges.isEmpty()) { if (&p == &P.order[0]) { put(0, Ev::Vol, qRound(t.volume * 10000)); put(0, Ev::Pan, qRound(t.pan * 10000)); } continue; }
                for (int pn = 0; pn < 2; ++pn) { QList<MixChange> ch; for (auto &c : t.mixChanges) if (c.pan == bool(pn)) ch << c; ch.prepend({0, 0, bool(pn), pn ? t.pan : t.volume, false});
                    auto valueAt = [&](double x) { int k = 0; while (k + 1 < ch.size() && (ch[k + 1].bar < p.bar || (ch[k + 1].bar == p.bar && ch[k + 1].pos <= x + 1e-6))) ++k; double v = ch[k].value; if (ch[k].linear && k + 1 < ch.size()) { double a = 0, z = 0, w = x * p.len; for (int q = 0; q < s.bars.size(); ++q) { const double l = s.barTicks(q); if (q == ch[k].bar) a += ch[k].pos * l; if (q < ch[k].bar) a += l; if (q == ch[k + 1].bar) z += ch[k + 1].pos * l; if (q < ch[k + 1].bar) z += l; if (q < p.bar) w += l; } if (z > a) v += (ch[k + 1].value - v) * qBound(0.0, (w - a) / (z - a), 1.0); } return v; };
                    QList<double> xs; for (double w = 0; w < p.len; w += 120) xs << w / p.len; for (auto &c : ch) if (c.bar == p.bar && c.pos < 1) xs << c.pos; std::sort(xs.begin(), xs.end()); for (double x : xs) if (const double v = valueAt(x); std::abs(v - val[pn]) > 1e-4) { val[pn] = v; put(p.start + x * p.len - .03, pn ? Ev::Pan : Ev::Vol, qRound(qBound(0.0, v, 1.0) * 10000)); } } }
        }
        for (int si = 0; si < t.staves.size(); ++si) {
        const Staff &st = t.staves[si]; const int need = t.perc ? 1 : st.stringed() ? st.tuning.size() + 0 : 1, base = P.chans.size(); const bool wide = base + need <= 250; const int nc = wide ? need : 1; for (int c = 0; c < nc; ++c) P.chans.push_back({ti, t.perc, t.program()}); if (int(P.chans.size()) > 255) break;
        auto elec = [](int p) { return p >= 26 && p <= 30; }; auto chan = [&](const Note &n) { return quint16(base + (nc > 1 && n.string >= 0 ? qMin(n.string, nc - 1) : 0)); };
        auto ev = [&](double k, Ev::T ty, int c, int a, int b) { P.events.push_back({qMax(0.0, k), ty, quint16(c), qint16(a), qint16(b), quint16(ti)}); };
        struct Live { bool on = false; double start, end; int key, vel, chan, prog; Note n; const Beat *beat = nullptr; bool ring = false; int sharps = 0; double glideTo = 0, glideAt = 0; }; QHash<int, Live> live; int prog = t.program(); QHash<int, bool> faded; int wah = 0;
        auto flush = [&](Live &l) {
            if (!l.on) return; l.on = false; double len = l.end - l.start; if (len < 1) return; int c = l.chan; if (!t.perc) { int want = l.prog; if (l.n.palmMute && elec(want)) want = 28; if (t.style == "BassSlap" && want >= 32 && want <= 35) want = 36; const int art = l.n.dead ? RseDead : l.n.harm != Harm::None ? RseHarmonic : l.n.palmMute ? RsePalmMute : l.n.hopoDest || l.n.lhTap ? RseHopo : RseNormal, open = l.n.string >= 0 && l.n.string < st.tuning.size() ? st.tuning[l.n.string] : qMax(0, l.key - 3); ev(l.start - .02, Ev::Program, c, want, art | qBound(0, open, 127) << 3); }
            bool bends = l.n.bend.on || l.n.vibrato || (l.beat && (l.beat->whammy.on || l.beat->barVibrato)) || l.glideTo != 0 || (l.n.slide & (SlInAbove | SlInBelow | SlOutDown | SlOutUp)); auto bend = [&](double k, double semis) { ev(k, Ev::Bend, c, qBound(0, int(8192 + semis / 12 * 8192), 16383), 0); };
            if (!t.perc && nc > 1) bend(l.start - .01, bends && l.n.bend.on ? l.n.bend.at(0) / 50 : bends && (l.n.slide & SlInBelow) ? -3 : bends && (l.n.slide & SlInAbove) ? 3 : 0);
            if (const int fd = l.beat ? l.beat->fade : 0; fd || faded.value(c)) { faded[c] = fd; if (!fd) ev(l.start - .01, Ev::Expr, c, 127, 0); else { const double w = qMin(len, l.beat->ticks()); for (double k = 0; k < w; k += 20) { const double x = k / w, e = fd == 1 ? x : fd == 2 ? 1 - x : std::sin(x * M_PI); ev(l.start + k - .01, Ev::Expr, c, qBound(0, int(127 * std::sqrt(e)), 127), 0); } if (fd == 1) ev(l.start + w, Ev::Expr, c, 127, 0); } }
            if (!l.n.ornament.isEmpty() && !t.perc) {
                const QString &o = l.n.ornament; const int up = neighbor(l.key, l.sharps, 1), lo = neighbor(l.key, l.sharps, -1); const bool turn = o.contains("Turn"); const QList<int> ks = o == "Turn" ? QList<int>{up, l.key, lo, l.key} : o == "InvertedTurn" ? QList<int>{lo, l.key, up, l.key} : QList<int>{l.key, o == "UpperMordent" ? up : lo, l.key};
                const double d = turn ? qMin(160.0, len / 4) : qMin(100.0, len / 4); double k = l.start; for (int i = 0; i < ks.size(); ++i) { const double e = i + 1 == ks.size() ? l.end : k + d; ev(k, Ev::On, c, qBound(0, ks[i], 127), i ? int(l.vel * .85) : l.vel); ev(e - 1, Ev::Off, c, qBound(0, ks[i], 127), 0); k = e; } return; }
            if (l.beat && l.beat->tremolo && !t.perc) { double st0 = PPQ * 4 / (l.beat->tremolo * 2.0); if (l.beat->tremolo == 8) st0 = PPQ / 2; for (double k = l.start; k < l.end - 1; k += st0) { ev(k, Ev::On, c, l.key, l.vel); ev(qMin(k + st0 * .95, l.end), Ev::Off, c, l.key, 0); } return; }
            if (l.n.trill >= 0 && !t.perc) { bool hi = false; for (double k = l.start; k < l.end - 1; k += 120, hi = !hi) { int key = hi ? l.n.trill : l.key; ev(k, Ev::On, c, key, hi ? int(l.vel * .75) : l.vel); ev(qMin(k + 118, l.end), Ev::Off, c, key, 0); } return; }
            ev(l.start, Ev::On, c, l.key, l.vel); ev(l.end, Ev::Off, c, l.key, 0);
            if (bends && nc > 1) for (double k = l.start + 20; k < l.end; k += 20) { double x = (k - l.start) / len, v = 0; if (l.n.bend.on) v += l.n.bend.at(x * 100) / 50; if (l.beat && l.beat->whammy.on) v += l.beat->whammy.at(qMin(100.0, x * 100)) / 50; int vb = qMax(l.n.vibrato, l.beat ? l.beat->barVibrato : 0); if (vb && k > l.start + 60) v += (vb == 2 ? .6 : .28) * std::sin((k - l.start) / PPQ * 2 * M_PI * 2.6); if (l.n.slide & SlInBelow) v += -3 * qMax(0.0, 1 - (k - l.start) / 120); if (l.n.slide & SlInAbove) v += 3 * qMax(0.0, 1 - (k - l.start) / 120); if (l.n.slide & SlOutDown) v -= 5 * qMax(0.0, (x - .6) / .4); if (l.n.slide & SlOutUp) v += 5 * qMax(0.0, (x - .6) / .4); if (l.glideTo != 0) v += l.glideTo * qBound(0.0, (k - (l.end - l.glideAt)) / l.glideAt, 1.0); bend(k, v); } };
        for (int oi = 0; oi < int(P.order.size()); ++oi) { const auto &p = P.order[oi]; int src = p.bar; while (src > 0 && src < st.bars.size() && !st.bars[src].simile.isEmpty()) src -= st.bars[src].simile == "Simple" ? 1 : 2; if (src >= st.bars.size()) continue; const Bar &bar = st.bars[qMax(0, src)]; const QString fe = s.bars[p.bar].triplet;
            for (int vi = 0; vi < bar.voices.size(); ++vi) { double tk = 0, gr = 0; const auto &bs = bar.voices[vi].beats; for (int bi = 0; bi < bs.size(); ++bi) { const Beat &b = bs[bi]; const double len = b.ticks(); double on, off;
                    if (b.grace) { int g = 1; while (bi + g < bs.size() && bs[bi + g].grace) ++g; double gl = 70; on = p.start + feel(tk, fe) + (b.grace == 2 ? gr * gl : -g * gl); off = on + gl; if (b.grace == 2) ++gr; } else { on = p.start + feel(tk, fe) + gr * 70; off = p.start + feel(qMin(tk + len, p.len), fe); gr = 0; if (tk >= p.len - .5) { tk += len; continue; } }
                    prog = t.sounds[t.soundAt(p.bar, (tk + 1) / p.len)].program;
                    if (b.wah != wah) { wah = b.wah; ev(on - .02, Ev::Wah, base, wah, 0); }
                    static const int vel[] = {28, 40, 53, 66, 80, 96, 110, 124}; QList<Note> ns = b.notes; std::sort(ns.begin(), ns.end(), [](auto &x, auto &y) { return x.string < y.string; }); const int dir = b.brush ? b.brush : b.arpeggio; const bool soft = !dir && t.autoBrush && !t.perc && ns.size() > 1; double st1 = b.arpeggio ? qMin(110.0, len / qMax(1, int(ns.size()) + 1)) : soft ? 12 : 22; const double inBeat = std::fmod(tk, PPQ * 4 / qMax(1, s.bars[p.bar].den)), accent = t.accentuation <= 0 || b.grace ? 1 : 1 + t.accentuation * (tk < 1 ? .5 : inBeat < 1 ? .2 : -.12);
                    if (b.rest() && !b.grace) for (auto &l : live) if (l.on && l.ring && (l.chan - base) >= 0 && vi == 0) { l.end = qMax(l.start + 1, qMin(l.end, on)); }
                    for (int ni = 0; ni < ns.size(); ++ni) { const Note &n = ns[ni]; int key = theory::sounding(t, st, n); const int slot = t.perc ? 10000 + n.artic + vi * 1000 : n.string >= 0 && t.stringed ? n.string : 100 + key + vi * 200; Live &l = live[slot];
                        if (n.tieDest && l.on) { l.end = off; if (n.vibrato) l.n.vibrato = n.vibrato; if (n.bend.on && !l.n.bend.on) l.n.bend = n.bend; if (n.slide) l.n.slide = n.slide; l.ring |= n.letRing; continue; }
                        if (n.harm == Harm::Natural && n.string >= 0 && n.string < st.tuning.size()) key = st.tuning[n.string] + st.capo + int(theory::harmonicOffset(n.hfret)); else if (n.harm != Harm::None) key += int(theory::harmonicOffset(n.hfret)); key = qBound(0, key, 127);
                        double delay = (dir || soft) && ns.size() > 1 ? (dir != 2 ? ni : ns.size() - 1 - ni) * st1 : 0, o1 = on + delay, o2 = off; double v = vel[qBound(0, b.dyn, 7)] * accent; if (n.ghost) v *= .6; if (n.accent & AcHeavy) v *= 1.3; else if (n.accent & AcNormal) v *= 1.15; if (n.hopoDest) v *= .82; if (b.grace) v *= .85; if (n.dead) { v *= .7; o2 = qMin(o2, o1 + 45); } if (n.palmMute) { v *= .92; o2 = qMin(o2, o1 + qMax(60.0, (o2 - o1) * qBound(.25, .78 - .6 * t.palmMute, .8))); } if (n.accent & AcStaccato) o2 = o1 + (o2 - o1) * .5; if (t.perc) o2 = o1 + 100;
                        if (l.on) { if (l.end > o1) l.end = o1; if ((l.n.slide & 3) && l.key != key) { l.glideTo = key - l.key; l.glideAt = qMin(180.0, (l.end - l.start) * .5); } flush(l); }
                        const bool open = (n.letRing || (t.autoLetRing && n.string >= 0 && !n.palmMute && !(n.accent & AcStaccato))) && !n.dead; l = Live{true, o1, open ? off + PPQ * (n.letRing ? 4 : 8) : o2, key, qBound(1, int(v), 127), chan(n), prog, n, &b, open, s.bars[p.bar].key}; }
                    tk += len; }
                }
        }
        for (auto &l : live) flush(l); }
    }
    std::stable_sort(P.events.begin(), P.events.end(), [](auto &a, auto &b) { return a.tick != b.tick ? a.tick < b.tick : a.type < b.type; });
    return P;
}
