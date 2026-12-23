// Lector binario de Guitar Pro 3, 4 y 5.
#include "formats.h"
#include <QStringDecoder>
#include <QtEndian>
#include <cstring>

namespace {
struct R {
    const QByteArray &d; qint64 p = 0; int v = 0;
    void need(qint64 n) { if (n < 0 || p + n > d.size()) throw FormatError{"El archivo termina antes de lo esperado"}; }
    int u8() { need(1); return quint8(d[p++]); }
    int s8() { need(1); return qint8(d[p++]); }
    int i16() { need(2); int x = qFromLittleEndian<qint16>(d.constData() + p); p += 2; return x; }
    int i32() { need(4); int x = qFromLittleEndian<qint32>(d.constData() + p); p += 4; return x; }
    void skip(int n) { need(n); p += n; }
    static QString dec(QByteArray b) { if (int z = b.indexOf('\0'); z >= 0) b.truncate(z); QStringDecoder u(QStringDecoder::Utf8); QString s = u(b); return u.hasError() ? QString::fromLatin1(b) : s; }
    QString fixed(int n) { int l = u8(); need(n); QByteArray b = d.mid(p, qMin(l, n)); p += n; return dec(b); }
    QString intByte() { int n = i32() - 1; u8(); need(n); QByteArray b = d.mid(p, qMax(0, n)); p += qMax(0, n); return dec(b); }
    QString intUnused() { i32(); int l = u8(); need(l); QByteArray b = d.mid(p, l); p += l; return dec(b); }
    QString intStr() { int l = i32(); need(l); QByteArray b = d.mid(p, l); p += l; return dec(b); }
    int count(int max, const char *w) { int c = i32(); if (c < 0 || c > max) throw FormatError{QString("Cantidad de %1 inválida (%2)").arg(w).arg(c)}; return c; }
};
double deltaToH(int f) { static const double h[] = {12, 12, 12, 3.2, 4, 5, 6, 7, 8.2, 9, 9.6, 12, 12}; if (f <= 0) return 12; f = f > 12 ? f - 12 : f; return h[qMin(f, 12)]; }

Curve readCurve(R &r) {
    r.u8(); r.i32(); int n = r.count(240, "puntos de bend"); QList<QPair<double, double>> p;
    for (int i = 0; i < n; ++i) { double o = r.i32() * 100.0 / 60, v = r.i32(); r.u8(); p << qMakePair(o, v / 2); }  // 100 = semitono → % de tono
    Curve c; if (p.isEmpty()) return c; c.on = true; c.origin = p.first().second; c.oOff = p.first().first; c.dest = p.last().second; c.dOff = p.last().first;
    if (p.size() == 2) { c.middle = (c.origin + c.dest) / 2; c.mOff1 = c.mOff2 = (c.oOff + c.dOff) / 2; }
    else if (p.size() > 2) {  // punto intermedio: el más alejado de la recta origen → destino, con su meseta
        int k = 1; double best = -1;
        for (int i = 1; i + 1 < p.size(); ++i) { double t = (p[i].first - c.oOff) / qMax(1.0, c.dOff - c.oOff), e = qAbs(p[i].second - (c.origin + (c.dest - c.origin) * t)); if (e > best) { best = e; k = i; } }
        c.middle = p[k].second; c.mOff1 = p[k].first; int j = k; while (j + 2 < p.size() && p[j + 1].second == c.middle) ++j; c.mOff2 = p[j].first;
    } else c.middle = c.dest;
    return c;
}
int brushDir(int up, int down) { return up > 0 ? 2 : down > 0 ? 1 : 0; }
}

Score parseGp345(const QByteArray &data) {
    R r{data}; Score s; QString ver = r.fixed(30); int q = ver.lastIndexOf('v'); auto vp = ver.mid(q + 1).split('.');
    r.v = vp.value(0).toInt() * 100 + vp.value(1).toInt(); const int v = r.v;
    if (!ver.startsWith("FICHIER GUITAR") || v < 300 || v >= 600) throw FormatError{"Versión de Guitar Pro no soportada: " + ver};
    s.title = r.intUnused(); s.subtitle = r.intUnused(); s.artist = r.intUnused(); s.album = r.intUnused(); s.words = r.intUnused(); s.music = v >= 500 ? r.intUnused() : s.words;
    s.copyright = r.intUnused(); s.tabber = r.intUnused(); s.instructions = r.intUnused(); int nl = r.count(1000, "líneas de aviso"); QStringList no; while (nl--) no << r.intUnused(); s.notices = no.join('\n');
    QString trip = "NoTripletFeel"; if (v < 500 && r.u8()) trip = "Triplet8th";
    int lyrTrack = -1; QList<QPair<int, QString>> lyr; if (v >= 400) { lyrTrack = r.i32() - 1; for (int i = 0; i < 5; ++i) { int b = r.i32() - 1; lyr << qMakePair(b, r.intStr()); } }
    if (v >= 510) r.skip(19);
    Tempo t0; if (v >= 500) { r.skip(28); r.i16(); for (int i = 0; i < 10; ++i) r.intByte(); t0.text = r.intByte(); }
    t0.bpm = r.i32(); if (t0.bpm <= 0) t0.bpm = 120; if (v >= 510) r.u8(); r.i32(); if (v >= 400) r.u8(); s.tempos << t0;
    struct Ch { int prog, vol, pan; }; QList<Ch> ch; for (int i = 0; i < 64; ++i) { int p = r.i32(), a = r.u8(), b = r.u8(); r.skip(6); ch << Ch{p, a, b}; }
    QMap<int, QStringList> tgt, jmp;
    if (v >= 500) { static const char *n[] = {"Coda", "DoubleCoda", "Segno", "SegnoSegno", "Fine", "DaCapo", "DaCapoAlCoda", "DaCapoAlDoubleCoda", "DaCapoAlFine", "DaSegno", "DaSegnoAlCoda", "DaSegnoAlDoubleCoda", "DaSegnoAlFine", "DaSegnoSegno", "DaSegnoSegnoAlCoda", "DaSegnoSegnoAlDoubleCoda", "DaSegnoSegnoAlFine", "DaCoda", "DaDoubleCoda"};
        for (int i = 0; i < 19; ++i) { int b = r.i16(); if (b > 0) (i < 5 ? tgt : jmp)[b - 1] << n[i]; } r.skip(4); }
    int nb = r.count(5000, "compases"), nt = r.count(200, "pistas");
    for (int i = 0; i < nb; ++i) {
        MasterBar m; if (i) { auto &p = s.bars.last(); m.num = p.num; m.den = p.den; m.key = p.key; m.minor = p.minor; }
        int f = r.u8(); if (f & 1) m.num = qMax(1, r.u8()); if (f & 2) m.den = qMax(1, r.u8()); m.repeatStart = f & 4; if (f & 8) m.repeatEnd = r.u8() + (v >= 500 ? 0 : 1);
        if ((f & 0x10) && v < 500) { int mask = r.u8(), used = 0; for (int k = i - 1; k >= 0; --k) { if (s.bars[k].repeatEnd && k != i - 1) break; used |= s.bars[k].endings; if (s.bars[k].repeatStart) break; } for (int b = 0; b < 8; ++b) if (mask > b && !(used & 1 << b)) m.endings |= 1 << b; }
        if (f & 0x20) { m.hasSection = true; m.section = r.intByte().trimmed(); r.skip(4); }
        if (f & 0x40) { m.key = qBound(-7, r.s8(), 7); m.minor = r.u8(); }
        if (v >= 500 && (f & 3)) r.skip(4);
        if (v >= 500) { m.endings = r.u8(); int tf = r.u8(); m.triplet = tf == 1 ? "Triplet8th" : tf == 2 ? "Triplet16th" : "NoTripletFeel"; r.u8(); } else m.triplet = trip;
        m.doubleBar = f & 0x80; m.targets = tgt.value(i); m.jumps = jmp.value(i); s.bars << m;
    }
    for (int i = 0; i < nt; ++i) {
        Track t; Staff &st = t.staves[0]; int f = r.u8(); t.name = r.fixed(40); t.perc = f & 1; if (v >= 500) { t.solo = f & 0x10; t.mute = f & 0x20; }
        int sc = r.count(7, "cuerdas"); QList<int> tu; for (int k = 0; k < 7; ++k) { int x = r.i32(); if (k < sc) tu.prepend(x); } st.tuning = tu;
        int port = r.i32() - 1, c = r.i32() - 1; r.i32(); r.i32(); int ci = port * 16 + c, prog = 25; if (ci >= 0 && ci < 64) { prog = qBound(0, ch[ci].prog, 127); t.volume = qMin(1.0, ch[ci].vol / 16.0); t.pan = qMin(1.0, ch[ci].pan / 16.0); }
        st.capo = r.i32(); int cr = r.u8(), cg = r.u8(), cb = r.u8(); r.u8(); t.color = QColor(cr, cg, cb);
        if (v >= 500) { r.u8(); r.skip(4); r.skip(12); r.skip(10); r.skip(2); r.skip(16); if (v >= 510) { r.skip(4); r.intByte(); r.intByte(); } }
        if (c == 9) t.perc = true;
        bool g = (prog >= 24 && prog <= 39) || prog == 105 || prog == 43; t.transpose = g && !t.perc ? -12 : 0;
        if (t.perc) { t.artics = defaultDrumKit(); t.transpose = 0; } t.sounds = {gmSound(prog, t.perc)}; t.rse = false; t.showTab = !t.perc; s.tracks << t;
    }
    QList<QList<QList<int>>> last(nt, QList<QList<int>>(2, QList<int>(8, 0))); int chordId = 0;
    for (int bi = 0; bi < nb; ++bi) for (int ti = 0; ti < nt; ++ti) {
        Track &t = s.tracks[ti]; Staff &st = t.staves[0]; const int ns = st.tuning.size(); Bar bar; bar.clef = t.perc ? "Neutral" : (!st.tuning.isEmpty() && st.tuning[0] < 35 && ns <= 6) ? "F4" : "G2";
        if (v >= 500) r.u8();
        for (int vi = 0; vi < (v >= 500 ? 2 : 1); ++vi) {
            int n = r.count(1000, "tiempos"); double pos = 0; bool any = false; QList<Beat> out;
            for (int k = 0; k < n; ++k) {
                Beat b; Beat gr; int f = r.u8(); if (f & 1) b.dots = 1; bool emptyBeat = false; if (f & 0x40) emptyBeat = !(r.u8() & 2);
                int d = r.s8(); b.dur = 4; if (d >= -2 && d <= 4) b.dur = 1 << (d + 2);
                if (f & 0x20) { b.tn = r.i32(); switch (b.tn) { case 3: b.td = 2; break; case 5: case 6: case 7: b.td = 4; break; case 9: case 10: case 11: case 12: case 13: b.td = 8; break; default: b.tn = b.td = 1; } }
                if (f & 2) {  // acorde
                    Chord c; QList<int> fr; int ff = 0;
                    auto frets = [&](int cnt) { for (int x = 0; x < cnt; ++x) { int z = r.i32(); if (x < ns) fr.prepend(z); } };
                    if (v >= 500) { r.skip(17); c.name = r.fixed(21); r.skip(4); ff = r.i32(); frets(7); r.skip(32); }
                    else if (r.u8()) { if (v >= 400) { r.skip(16); c.name = r.fixed(21); r.skip(4); ff = r.i32(); frets(7); r.skip(32); } else { r.skip(25); c.name = r.fixed(34); ff = r.i32(); frets(6); r.skip(36); } }
                    else { c.name = r.intByte(); ff = r.i32(); if (ff > 0) frets(v >= 406 ? 7 : 6); }
                    c.baseFret = qMax(0, ff - 1); for (int &x : fr) if (x > 0) x = qMax(0, x - c.baseFret); c.frets = fr;
                    if (!c.name.isEmpty()) { QString id; for (auto it = st.chords.begin(); it != st.chords.end(); ++it) if (it->name == c.name && it->frets == c.frets && it->baseFret == c.baseFret) id = it.key(); if (id.isEmpty()) { id = QString::number(chordId++); st.chords[id] = c; } b.chord = id; }
                }
                if (f & 4) b.text = r.intUnused();
                Harm bh = Harm::None;
                if (f & 8) {
                    int a = r.u8(), a2 = v >= 400 ? r.u8() : 0; if (a & 0x10) b.fade = 1; if ((v < 400 && (a & 1)) || (a & 2)) b.barVibrato = 1; if (a2 & 1) b.rasgueado = "ii_1";
                    int sp = 0; if (a & 0x20) { sp = r.s8(); if (v < 400) { if (sp == 0) { b.whammy.on = true; double x = r.i32() / 2.0; b.whammy.middle = -x; b.whammy.mOff1 = b.whammy.mOff2 = 50; } else r.i32(); } }
                    if (sp == 1) b.extraProps << "\x02tap"; b.slap = sp == 2; b.pop = sp == 3;
                    if (a2 & 4) b.whammy = readCurve(r);
                    if (a & 0x40) { int x = r.u8(), y = r.u8(); b.brush = v < 500 ? brushDir(y, x) : brushDir(x, y); }
                    if (a2 & 2) { int x = r.s8(); b.pick = x == 1 ? 2 : x == 2 ? 1 : 0; }
                    if (v < 400) { if (a & 4) bh = Harm::Natural; if (a & 8) bh = Harm::Artificial; }
                }
                if (f & 0x10) {
                    int ins = r.s8(); if (v >= 500) r.skip(16); int vol = r.s8(), pan = r.s8(), c1 = r.s8(), c2 = r.s8(), c3 = r.s8(), c4 = r.s8(); QString tn; if (v >= 500) tn = r.intByte(); int tp = r.i32();
                    for (int x : {vol, pan, c1, c2, c3, c4}) if (x >= 0) r.u8(); int td = 0; if (tp >= 0) { td = r.s8(); if (v >= 510) r.u8(); } if (v >= 400) r.u8();
                    if (v >= 500) { int w = r.s8(); if (w >= 100) b.wah = 2; else if (w >= 0) b.wah = 1; } if (v >= 510) { r.intByte(); r.intByte(); }
                    double frac = pos / s.bars[bi].ticks(); if (frac > 0.999) frac = 0; if (vol >= 0) t.mixChanges << MixChange{bi, frac, false, qMin(1.0, vol / 16.0)}; if (pan >= 0) t.mixChanges << MixChange{bi, frac, true, qMin(1.0, pan / 16.0)};
                    if (ins >= 0 && !t.perc) { int k = -1; for (int q = 0; q < t.sounds.size(); ++q) if (t.sounds[q].program == ins) k = q; if (k < 0) { k = t.sounds.size(); t.sounds << gmSound(ins); } if (bi == 0 && pos == 0) t.sound = k; else t.soundChanges << SoundChange{bi, frac, k}; }
                    if (tp > 0) { bool dup = false; for (auto &x : s.tempos) if (x.bar == bi && qAbs(x.pos - frac) < 1e-4) { x.bpm = tp; dup = true; } if (!dup) s.tempos << Tempo{bi, frac, double(tp), 2, false, true, tn}; }
                    Q_UNUSED(td);
                }
                int sf = r.u8();
                for (int i = 6; i >= 0; --i) if (sf & 1 << i) {
                    if (6 - i >= ns) continue; int str = ns - 1 - (6 - i);
                    Note nn; nn.string = str; int nf = r.u8(); if (nf & 2) nn.accent |= AcHeavy; else if (nf & 0x40) nn.accent |= AcNormal; nn.ghost = nf & 4;
                    if (nf & 0x20) { int ty = r.u8(); nn.dead = ty == 3; nn.tieDest = ty == 2; } if ((nf & 1) && v < 500) r.skip(2);
                    if (nf & 0x10) b.dyn = qBound(0, r.s8() - 1, 7); const bool has = nf & 0x20;
                    if (has) { nn.fret = r.s8(); if (nn.fret < 0 && !t.perc) { nn.dead = true; nn.fret = 0; } }
                    static const char *lf[] = {"P", "I", "M", "A", "C"}; if (nf & 0x80) { int a = r.s8(), c = r.s8(); if (a >= 0 && a < 5) nn.leftFinger = lf[a]; if (c >= 0 && c < 5) nn.rightFinger = lf[c]; }
                    if (v >= 500) { if (nf & 1) r.skip(8); r.u8(); }
                    if (nf & 8) {
                        int e = r.u8(), e2 = v >= 400 ? r.u8() : 0; if (e & 1) nn.bend = readCurve(r);
                        if (e & 0x10) { Note g; g.string = str; g.fret = r.s8(); if (g.fret < 0) { g.fret = 0; g.dead = true; } int gd = r.s8(), tr = r.s8(); r.u8(); int gt = 1; if (v >= 500) { int gf = r.u8(); if (gf & 1) g.dead = true; if (gf & 2) gt = 2; }
                            if (tr == 1) g.slide = SlLegato; if (tr == 3) { g.hopoOrigin = true; nn.hopoDest = true; } gr.dyn = qBound(0, gd - 1, 7); gr.grace = gt; gr.dur = 32; if (t.perc) { g.artic = articulationFor(t, g.fret); g.string = -1; g.fret = 0; } gr.notes << g; }
                        if (e2 & 4) { int m = r.u8(); b.tremolo = m <= 1 ? 8 : m == 2 ? 16 : 32; }
                        if (e2 & 8) { int x = r.s8(); if (v >= 500) nn.slide = x & 63; else nn.slide = x == 1 ? SlShift : x == 2 ? SlLegato : x == 3 ? SlOutDown : x == 4 ? SlOutUp : x == -1 ? SlInBelow : x == -2 ? SlInAbove : 0; } else if (v < 400 && (e & 4)) nn.slide = SlShift;
                        if (e2 & 0x10) { int ty = r.u8(); if (v >= 500) { if (ty == 1) { nn.harm = Harm::Natural; nn.hfret = deltaToH(nn.fret); } else if (ty == 2) { int tone = r.u8(), acc = r.u8(), oc = r.u8(); if (acc == 255) acc = -1; int target = tone + acc + oc * 12, played = (nn.fret + st.tuning[str]) % 12; if (target < played) target += 12; nn.harm = Harm::Artificial; nn.hfret = deltaToH(target - played); } else if (ty == 3) { nn.harm = Harm::Tap; nn.hfret = deltaToH(r.u8()); } else if (ty == 4) { nn.harm = Harm::Pinch; } else if (ty == 5) nn.harm = Harm::Semi; }
                            else { if (ty == 1) { nn.harm = Harm::Natural; nn.hfret = deltaToH(nn.fret); } else if (ty == 3) nn.harm = Harm::Tap; else if (ty == 4) nn.harm = Harm::Pinch; else if (ty == 5) nn.harm = Harm::Semi; else if (ty == 15) { nn.harm = Harm::Artificial; nn.hfret = 5; } else if (ty == 17) { nn.harm = Harm::Artificial; nn.hfret = 7; } else if (ty == 22) nn.harm = Harm::Artificial; } }
                        if (e2 & 0x20) { int tf = r.u8(); r.u8(); if (has) nn.trill = tf + st.tuning[str] + st.capo; }
                        nn.letRing = e & 8; nn.hopoOrigin = e & 2; if (e2 & 0x40) nn.vibrato = 1; nn.palmMute = e2 & 2; if (e2 & 1) nn.accent |= AcStaccato;
                    }
                    if (!has) continue;
                    if (bh != Harm::None) { nn.harm = bh; nn.hfret = deltaToH(nn.fret); }
                    if (b.extraProps.contains("\x02tap")) nn.tapped = true;
                    if (t.perc) { nn.artic = articulationFor(t, nn.fret); nn.string = -1; nn.fret = 0; }
                    else if (nn.tieDest) nn.fret = last[ti][vi][str]; else last[ti][vi][str] = nn.fret;
                    b.notes << nn;
                }
                b.extraProps.clear();
                if (v >= 500) { int f2 = r.i16(); if (f2 & 0x10) b.ottavia = "8va"; if (f2 & 0x20) b.ottavia = "8vb"; if (f2 & 0x40) b.ottavia = "15ma"; if (f2 & 0x100) b.ottavia = "15mb"; if (f2 & 0x800) r.u8(); }
                if (!gr.notes.isEmpty()) out << gr;
                if (!emptyBeat) any = true; pos += b.ticks(); out << b;
            }
            if (vi == 0 || any) bar.voices[vi].beats = out;
        }
        if (bar.voices[0].beats.isEmpty()) bar.voices[0].beats << Beat{};
        st.bars << bar;
    }
    // El formato antiguo solo marca el origen de ligados: se completan los destinos.
    for (auto &t : s.tracks) { auto &st = t.staves[0]; const int ns = qMax(1, int(st.tuning.size()));
        for (int vi = 0; vi < 2; ++vi) { QList<Note *> prev(ns, nullptr); QList<int> seen(ns, -9); int k = 0;
            for (auto &bar : st.bars) for (auto &b : bar.voices[vi].beats) { ++k; for (auto &n : b.notes) { if (n.string < 0) continue; const bool next = seen[n.string] >= k - 1; seen[n.string] = k; Note *&p = prev[n.string]; if (p) { if (n.tieDest) p->tieOrigin = true; if (p->hopoOrigin && next) n.hopoDest = true; } p = &n; } } }
        if (t.perc) { st.tuning.clear(); } t.normalize(); }
    // Letra: una sílaba por nota desde el compás indicado.
    if (lyrTrack >= 0 && lyrTrack < s.tracks.size()) { auto &bars = s.tracks[lyrTrack].staves[0].bars;
        for (int l = 0; l < lyr.size(); ++l) { QStringList syl; QString cur; bool br = false; for (QChar c : lyr[l].second) { if (c == '[') br = true; else if (c == ']') br = false; else if (br) continue; else if (c == ' ' || c == '\n' || c == '\r') { if (!cur.isEmpty()) syl << cur; cur.clear(); } else if (c == '-') { syl << cur + "-"; cur.clear(); } else cur += c == '+' ? QChar(' ') : c; } if (!cur.isEmpty()) syl << cur;
            int i = 0; for (int b = qMax(0, lyr[l].first); b < bars.size() && i < syl.size(); ++b) for (auto &be : bars[b].voices[0].beats) { if (be.rest() || be.grace || i >= syl.size()) continue; bool tie = true; for (auto &n : be.notes) tie &= n.tieDest; if (tie) continue; while (be.lyrics.size() <= l) be.lyrics << QString(); be.lyrics[l] = syl[i++]; } } }
    std::stable_sort(s.tempos.begin(), s.tempos.end(), [](auto &a, auto &b) { return a.bar + a.pos < b.bar + b.pos; });
    if (s.bars.isEmpty()) throw FormatError{"La partitura no tiene compases"};
    return s;
}
