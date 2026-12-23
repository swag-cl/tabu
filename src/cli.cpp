// Volcado en JSON para comparar el lector con otras implementaciones.
#include "formats.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
QByteArray dumpJson(const Score &s) {
    QJsonObject o; o["title"] = s.title; o["artist"] = s.artist; QJsonArray mb;
    for (auto &m : s.bars) mb << QJsonObject{{"n", m.num}, {"d", m.den}, {"rs", m.repeatStart}, {"re", m.repeatEnd}, {"e", m.endings}, {"s", m.section}};
    o["mb"] = mb; QJsonArray tr;
    for (auto &t : s.tracks) { QJsonArray sts; for (auto &st : t.staves) { QJsonArray bars; for (auto &b : st.bars) { QJsonArray vs; for (auto &v : b.voices) { QJsonArray bs; for (auto &be : v.beats) { QJsonArray ns; QList<Note> l = be.notes; std::sort(l.begin(), l.end(), [&](auto &a, auto &c) { return a.string != c.string ? a.string < c.string : theory::sounding(t, st, a) < theory::sounding(t, st, c); });
        for (auto &n : l) { QString fx; if (n.tieDest) fx += "t"; if (n.dead) fx += "x"; if (n.ghost) fx += "g"; if (n.palmMute) fx += "p"; if (n.letRing) fx += "l"; if (n.hopoOrigin) fx += "h"; if (n.vibrato) fx += "v"; if (n.bend.on) fx += "b"; if (n.harm != Harm::None) fx += "H"; if (n.trill >= 0) fx += "r"; if (n.accent & 1) fx += "s"; if (n.accent & 12) fx += "A";
            ns << QJsonArray{t.perc ? -1 : n.string, theory::sounding(t, st, n), n.slide, fx}; }
        bs << QJsonObject{{"d", be.dur}, {"o", be.dots}, {"t", QString("%1:%2").arg(be.tn).arg(be.td)}, {"g", be.grace}, {"y", be.dyn}, {"n", ns}}; } vs << bs; } bars << vs; } QJsonArray tu; for (int x : st.tuning) tu << x; sts << QJsonObject{{"tuning", tu}, {"capo", st.capo}, {"bars", bars}}; } tr << QJsonObject{{"name", t.name}, {"perc", t.perc}, {"prog", t.program()}, {"staves", sts}}; }
    o["tr"] = tr; if (s.audio.present) { QJsonArray q; for (auto &x : s.audio.sync) q << QJsonArray{x.bar, x.occ, x.pos, qRound(x.tempo * 1000), x.frame}; o["audio"] = QJsonObject{{"file", s.audio.file}, {"pad", s.audio.padding}, {"on", s.audio.enabled}, {"vol", qRound(s.audio.volume * 1000)}, {"sync", q}}; } return QJsonDocument(o).toJson(QJsonDocument::Compact);
}
