// Exportación a MIDI y a tablatura ASCII.
#include "formats.h"
#include "playback.h"
#include <QSaveFile>
#include <QtEndian>
#include <cmath>
static void var(QByteArray &b, quint32 v) { char t[5]; int n = 0; do { t[n++] = v & 127; v >>= 7; } while (v); while (n--) b.append(char(t[n] | (n ? 128 : 0))); }
void exportMidi(const Score &s, const QString &path) {
    Performance p = perform(s); QByteArray out; auto chunk = [&](const char *id, const QByteArray &d) { out += id; quint32 n = qToBigEndian(quint32(d.size())); out.append(reinterpret_cast<char *>(&n), 4); out += d; };
    QByteArray h; for (quint16 v : {quint16(1), quint16(s.tracks.size() + 1), quint16(960)}) { v = qToBigEndian(v); h.append(reinterpret_cast<char *>(&v), 2); } chunk("MThd", h);
    QByteArray t; double at = 0; struct M { double tick; QByteArray d; }; QList<M> ms; for (auto &x : p.tempos) { quint32 us = 60000000 / x.qpm; ms << M{x.tick, QByteArray("\xFF\x51\x03", 3) + char(us >> 16) + char(us >> 8) + char(us)}; } int pn = 0, pd = 0; for (auto &o : p.order) { auto &b = s.bars[o.bar]; if (b.num != pn || b.den != pd) { int l = 0; for (int d = b.den; d > 1; d >>= 1) ++l; ms << M{o.start, QByteArray("\xFF\x58\x04", 3) + char(b.num) + char(l) + char(24) + char(8)}; pn = b.num; pd = b.den; } }
    std::stable_sort(ms.begin(), ms.end(), [](auto &a, auto &b) { return a.tick < b.tick; }); for (auto &m : ms) { var(t, qRound(m.tick - at)); at += qRound(m.tick - at); t += m.d; } t += QByteArray("\0\xFF\x2F\0", 4); chunk("MTrk", t);
    int next = 0; for (int i = 0; i < s.tracks.size(); ++i) { auto &tr = s.tracks[i]; int ch = 9; if (!tr.perc) { ch = next % 16; if (ch == 9) { ++next; ch = 10; } ++next; } QByteArray d, nm = tr.name.toUtf8(); d += QByteArray("\0\xFF\x03", 3); var(d, nm.size()); d += nm; auto m3 = [&](int a, int b, int c) { d += char(a | ch); d += char(b); if (c >= 0) d += char(c); };
        d += char(0); m3(0xC0, tr.program(), -1); d += char(0); m3(0xB0, 7, qRound(std::sqrt(tr.volume) * 127)); d += char(0); m3(0xB0, 10, qRound(tr.pan * 127)); for (auto [a, b] : {std::pair{101, 0}, {100, 0}, {6, 12}}) { d += char(0); m3(0xB0, a, b); }
        qint64 cur = 0; for (auto &e : p.events) { if (e.track != i || e.type == Ev::Click || e.type == Ev::Sound || e.type == Ev::Wah) continue; qint64 k = qRound64(e.tick); var(d, quint32(qMax<qint64>(0, k - cur))); cur = qMax(cur, k); if (e.type == Ev::On) m3(0x90, e.a, e.b); else if (e.type == Ev::Off) m3(0x80, e.a, 0); else if (e.type == Ev::Bend) m3(0xE0, e.a & 127, e.a >> 7); else if (e.type == Ev::Expr) m3(0xB0, 11, e.a); else if (e.type == Ev::Vol) m3(0xB0, 7, qRound(std::sqrt(e.a / 10000.0) * 127)); else if (e.type == Ev::Pan) m3(0xB0, 10, qRound(e.a / 10000.0 * 127)); else m3(0xC0, e.a, -1); } d += QByteArray("\0\xFF\x2F\0", 4); chunk("MTrk", d); }
    QSaveFile f(path); if (!f.open(QIODevice::WriteOnly)) throw FormatError{f.errorString()}; f.write(out); if (!f.commit()) throw FormatError{f.errorString()};
}
QString exportAscii(const Score &s, int ti) {
    auto &t = s.tracks[ti]; auto &st = t.staves[0]; const int n = st.tuning.size(); QString out = s.title + "\n" + s.artist + "\n\n" + t.name + "\n\n"; if (!n) return out + "Esta pista no tiene tablatura.\n"; QStringList l(n); auto start = [&] { for (int i = 0; i < n; ++i) l[i] = theory::noteName(st.tuning[n - 1 - i]).leftJustified(2) + "|"; }; auto flush = [&] { out += l.join('\n') + "\n\n"; start(); }; start();
    for (int b = 0; b < st.bars.size(); ++b) { QStringList m(n); for (int i = 0; i < n; ++i) m[i] = "-"; for (auto &be : st.bars[b].voices[0].beats) { int w = qMax(2, int(be.ticks() / 240) + 2); QStringList c(n); int mx = 0; for (auto &x : be.notes) if (x.string >= 0) { QString q = x.tieDest ? "" : x.dead ? "x" : QString::number(x.fret); if (x.ghost) q = "(" + q + ")"; if (x.harm != Harm::None) q = "<" + q + ">"; if (x.bend.on) q += "b"; if (x.vibrato) q += "~"; if (x.hopoOrigin) q += "h"; if (x.slide & 3) q += "s"; c[n - 1 - x.string] = q; mx = qMax(mx, int(q.size())); } w = qMax(w, mx + 1); for (int i = 0; i < n; ++i) m[i] += c[i].leftJustified(w, '-'); }
        if (l[0].size() + m[0].size() > 100 && l[0].size() > 4) flush(); if (s.bars[b].hasSection) { if (l[0].size() > 4) flush(); out += "[" + s.bars[b].section + "]\n"; } for (int i = 0; i < n; ++i) l[i] += m[i] + "|"; } flush(); return out;
}
