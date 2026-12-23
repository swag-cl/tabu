#include "layout.h"
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <cmath>
#include <map>

// ---------- Tipografía musical (SMuFL) ----------
static QString gFamily;
void loadMusicFont() { if (!gFamily.isEmpty()) return; int id = QFontDatabase::addApplicationFont(":/fonts/Bravura.otf"); gFamily = QFontDatabase::applicationFontFamilies(id).value(0, "Bravura"); }
static const QPainterPath &glyph(int cp) {
    static QHash<int, QPainterPath> c; auto it = c.find(cp); if (it != c.end()) return *it;
    loadMusicFont(); QFont f(gFamily); f.setPixelSize(400); f.setHintingPreference(QFont::PreferNoHinting); QPainterPath p; p.addText(0, 0, f, QString(QChar(cp))); return *c.insert(cp, p);
}
static double gw(int cp) { return glyph(cp).boundingRect().right() / 100.0; }  // ancho en espacios de pentagrama
void paintGlyph(QPainter &p, int cp, QPointF at, double sp, const QColor &c) { p.save(); p.translate(at); p.scale(sp / 100, sp / 100); p.fillPath(glyph(cp), c); p.restore(); }
InkSet paperInks(bool d) { return d ? InkSet{{232, 232, 236}, {130, 130, 140}, {255, 110, 100}, {150, 130, 255}, {30, 30, 34}, {110, 110, 120}} : InkSet{{24, 24, 28}, {150, 150, 158}, {212, 40, 40}, {92, 66, 200}, {255, 255, 255}, {120, 120, 128}}; }
static QFont textFont(const Item &i) { QFont f(i.serif ? "Libertinus Serif" : "Inter"); if (i.serif) f.setStyleHint(QFont::Serif); f.setPixelSize(qMax(1, int(std::round(i.size * 4)))); f.setBold(i.bold); f.setItalic(i.italic); f.setHintingPreference(QFont::PreferNoHinting); return f; }
void paintItems(QPainter &p, const QList<Item> &items, const InkSet &k) {
    auto col = [&](Ink i) { switch (i) { case Ink::Faint: return k.faint; case Ink::Error: return k.error; case Ink::Accent: return k.accent; case Ink::Paper: return k.paper; case Ink::Line: return k.line; default: return k.normal; } };
    for (auto &i : items) switch (i.kind) {
        case Item::Glyph: paintGlyph(p, i.cp, {i.x, i.y}, i.size, col(i.ink)); break;
        case Item::Line: p.setPen(QPen(col(i.ink), i.size, Qt::SolidLine, Qt::FlatCap)); p.drawLine(QPointF(i.x, i.y), QPointF(i.x2, i.y2)); break;
        case Item::Rect: p.fillRect(QRectF(i.x, i.y, i.x2, i.y2), col(i.ink)); break;
        case Item::Path: if (i.size > 0) p.strokePath(i.path, QPen(col(i.ink), i.size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); else p.fillPath(i.path, col(i.ink)); break;
        case Item::Text: { QFont f = textFont(i); QFontMetricsF m(f); double w = m.horizontalAdvance(i.text) / 4; p.save(); p.translate(i.x - (i.align + 1) * w / 2, i.y); p.scale(.25, .25); p.setFont(f); p.setPen(col(i.ink)); p.drawText(QPointF(0, 0), i.text); p.restore(); break; }
    }
}
static double textW(const QString &s, double size, bool bold = false) { Item i{Item::Text}; i.size = size; i.bold = bold; return QFontMetricsF(textFont(i)).horizontalAdvance(s) / 4; }

// ---------- Consultas ----------
double Layout::xAt(int bar, double tick) const {
    if (bar < 0 || bar >= barSystem.size()) return 0; for (auto &b : systems[barSystem[bar]].bars) if (b.bar == bar) {
        for (int i = 0; i + 1 < b.ticks.size(); ++i) if (tick < b.ticks[i + 1].first) { auto &a = b.ticks[i], &c = b.ticks[i + 1]; return a.second + (c.second - a.second) * qBound(0.0, (tick - a.first) / qMax(1.0, c.first - a.first), 1.0); }
        return b.ticks.isEmpty() ? b.x : b.ticks.last().second; }
    return 0;
}
const StaffPos *Layout::staffPos(int s, int t, int st) const { if (s < 0 || s >= systems.size()) return nullptr; for (auto &p : systems[s].staves) if (p.track == t && p.staff == st) return &p; return nullptr; }
bool Layout::hit(QPointF p, int voice, BeatRef &ref, int &string) const {
    int si = -1; for (int i = 0; i < systems.size(); ++i) if (p.y() >= systems[i].rect.top() && p.y() <= systems[i].rect.bottom() && p.x() >= systems[i].rect.left() - 20 && p.x() <= systems[i].rect.right() + 20) si = i;
    if (si < 0) return false; auto &s = systems[si]; const StaffPos *sp = nullptr; double bd = 1e9;
    for (auto &x : s.staves) { double d = p.y() < x.top ? x.top - p.y() : p.y() > x.bottom ? p.y() - x.bottom : 0; if (d < bd) { bd = d; sp = &x; } }
    if (!sp || bd > 60) return false; int bar = s.bars.first().bar; for (auto &b : s.bars) if (p.x() >= b.x) bar = b.bar;
    double best = 1e9; const BeatPos *bp = nullptr; for (int pass = 0; pass < 2 && !bp; ++pass) for (auto &b : beats) if (b.ref.track == sp->track && b.ref.staff == sp->staff && b.ref.bar == bar && (pass || b.ref.voice == voice)) { double d = std::abs(b.x - p.x()); if (d < best) { best = d; bp = &b; } }
    if (!bp) return false; ref = bp->ref; string = -1; if (sp->tabY >= 0 && p.y() > sp->tabY - this->sp * 1.5) string = qBound(0, sp->strings - 1 - int(std::round((p.y() - sp->tabY) / (this->sp * 1.5))), sp->strings - 1); return true;
}

// ---------- Grabado ----------
namespace {
constexpr double TabGap = 1.5;  // separación entre cuerdas, en espacios
struct Col { double tick; double left = 0.6, right = 1.3; double x = 0; };
struct Ctx {
    const Score &s; const LayoutOptions &o; double sp; QList<Item> *out = nullptr;
    Item &add(Item::Kind k) { out->append(Item{k}); return out->last(); }
    void g(int cp, double x, double y, double scale = 1, Ink ink = Ink::Normal) { auto &i = add(Item::Glyph); i.cp = cp; i.x = x; i.y = y; i.size = sp * scale; i.ink = ink; }
    void line(double x, double y, double x2, double y2, double w, Ink ink = Ink::Normal) { auto &i = add(Item::Line); i.x = x; i.y = y; i.x2 = x2; i.y2 = y2; i.size = w; i.ink = ink; }
    void text(const QString &t, double x, double y, double size, int al = 0, bool b = false, bool it = false, Ink ink = Ink::Normal, bool serif = false) { auto &i = add(Item::Text); i.text = t; i.x = x; i.y = y; i.size = size; i.align = al; i.bold = b; i.italic = it; i.ink = ink; i.serif = serif; }
    void rect(double x, double y, double w, double h, Ink ink) { auto &i = add(Item::Rect); i.x = x; i.y = y; i.x2 = w; i.y2 = h; i.ink = ink; }
    void path(const QPainterPath &p, double w = 0, Ink ink = Ink::Normal) { auto &i = add(Item::Path); i.path = p; i.size = w; i.ink = ink; }
    void arc(double x1, double x2, double y, double h) { QPainterPath p; p.moveTo(x1, y); double m = (x2 - x1) * .3, t = h > 0 ? .16 * sp : -.16 * sp; p.cubicTo(x1 + m, y + h, x2 - m, y + h, x2, y); p.cubicTo(x2 - m, y + h + t, x1 + m, y + h + t, x1, y); path(p); }
    void wave(double x1, double x2, double y, double amp) { QPainterPath p; p.moveTo(x1, y); double st = sp * .75; int s = -1; for (double x = x1; x < x2 - st / 2; x += st, s = -s) p.quadTo(x + st / 2, y + s * amp * sp, x + st, y); path(p, .16 * sp); }
};
QString barreText(const Beat &b) { static const char *t[] = {"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"}; QString r; int n = b.barre; while (n >= 10) { r += "X"; n -= 10; } return (b.halfBarre ? "½C" : "C") + r + t[n]; }
QString leftFinger(const QString &f) { static const QHash<QString, QString> m{{"P", "T"}, {"I", "1"}, {"M", "2"}, {"A", "3"}, {"C", "4"}, {"Open", "0"}}; return m.value(f, f); }
int clefBottom(const QString &c) { return c == "F4" ? 18 : c == "C3" ? 24 : c == "C4" ? 22 : 30; }  // paso diatónico de la línea inferior
int ottShift(const QString &o) { return o == "8va" ? 12 : o == "8vb" ? -12 : o == "15ma" ? 24 : o == "15mb" ? -24 : 0; }
int headCp(const QString &h, int dur) {
    static const QHash<QString, int> m{{"noteheadBlack", 0xE0A4}, {"noteheadHalf", 0xE0A3}, {"noteheadWhole", 0xE0A2}, {"noteheadXBlack", 0xE0A9}, {"noteheadXHalf", 0xE0A8}, {"noteheadXWhole", 0xE0A7}, {"noteheadCircleX", 0xE0B3}, {"noteheadDiamondWhite", 0xE0DD}, {"noteheadDiamondBlack", 0xE0DB}, {"noteheadTriangleUpBlack", 0xE0BE}, {"noteheadTriangleUpHalf", 0xE0BD}, {"noteheadTriangleUpWhole", 0xE0BB}, {"noteheadCircleSlash", 0xE0F7}, {"noteheadPlusBlack", 0xE0AF}, {"noteheadSquareBlack", 0xE0B9}, {"noteheadSlashedBlack1", 0xE0CF}, {"noteheadHeavyX", 0xE0F8}, {"noteheadTriangleDownBlack", 0xE0C7}};
    return m.value(h, dur >= 4 ? 0xE0A4 : dur == 2 ? 0xE0A3 : 0xE0A2);
}
int restCp(int d) { int i = 0; while (d > 1) { d >>= 1; ++i; } return 0xE4E3 + i; }
struct NotePos { double y; int step, alt; int cp; bool acc = false; const Note *n; int midi; };  // y en espacios desde la línea superior

QList<NotePos> notePositions(const Track &t, const Staff &st, const Bar &b, const Beat &be, int key) {
    QList<NotePos> r; for (auto &n : be.notes) {
        NotePos p{}; p.n = &n; if (t.perc) { auto a = n.artic < t.artics.size() ? t.artics[n.artic] : Articulation{}; p.y = a.line * .5; p.cp = headCp(a.heads.value(be.dur >= 4 ? 0 : be.dur == 2 ? 1 : 2), be.dur); }
        else { int m = theory::sounding(t, st, n) - t.transpose - ottShift(b.ottavia) - ottShift(be.ottavia); p.midi = m; auto s = theory::spell(m, key, &n); p.step = s.step; p.alt = s.alt; p.y = 4 - (s.step - clefBottom(b.clef)) * .5; p.cp = n.dead ? 0xE0A9 : n.harm != Harm::None ? (be.dur >= 4 ? 0xE0DB : 0xE0DD) : headCp({}, be.dur); }
        r << p; }
    std::sort(r.begin(), r.end(), [](auto &a, auto &c) { return a.y > c.y; }); return r;
}
QString fretText(const Note &n) { QString s = n.dead ? "X" : QString::number(n.fret); if (n.harm == Harm::Natural) s = "⟨" + s + "⟩"; if (n.ghost) s = "(" + s + ")"; return s; }

QList<QList<int>> beamGroups(const Voice &v, const MasterBar &m) {
    double unit = m.den >= 8 && m.num % 3 == 0 ? PPQ * 12 / m.den : m.den == 2 ? PPQ : PPQ * 4 / qMin(m.den, 4); QList<QList<int>> g; double t = 0; int last = -1; QList<int> cur;
    auto flush = [&] { if (!cur.isEmpty()) g << cur; cur.clear(); };
    for (int i = 0; i < v.beats.size(); ++i) { auto &b = v.beats[i]; if (b.grace) continue; int u = int((t + 1e-6) / unit); if (b.dur < 8 || b.rest()) { flush(); if (!b.rest()) g << QList<int>{i}; } else { if (u != last) flush(); cur << i; } last = u; t += b.ticks(); }
    flush(); return g;
}
int levels(int d) { int l = 0; while (d >= 8) { ++l; d >>= 1; } return l; }

// Corchetes de tuplet: agrupa hasta completar el valor.
QList<QPair<int, int>> tupletGroups(const Voice &v) { QList<QPair<int, int>> r; int st = -1; double acc = 0, need = 0; for (int i = 0; i < v.beats.size(); ++i) { auto &b = v.beats[i]; if (b.grace) continue; if (b.tn == b.td) { if (st >= 0) r << qMakePair(st, i - 1); st = -1; continue; } if (st < 0) { st = i; acc = 0; need = PPQ * 4 / b.dur * b.td; } acc += b.ticks(); need = qMin(need, qMax(acc, PPQ * 4 / b.dur * b.td)); bool end = acc >= need - 1e-3 && std::abs(std::fmod(acc + 1e-6, PPQ / 2)) < 1e-3; if (end) { r << qMakePair(st, i); st = -1; } } if (st >= 0) r << qMakePair(st, int(v.beats.size()) - 1); return r; }

void beams(Ctx &c, const QList<double> &xs, const QList<int> &lv, double x0, double y0, double slope, bool up) {
    const double th = .5 * c.sp, dy = (up ? 1 : -1) * .75 * c.sp;
    for (int l = 1; l <= 5; ++l) for (int i = 0; i < xs.size();) { if (lv[i] < l) { ++i; continue; } int j = i; while (j + 1 < xs.size() && lv[j + 1] >= l) ++j; double a = xs[i], b = xs[j]; if (i == j) { if (l == 1 && xs.size() == 1) { i = j + 1; continue; } if (i > 0) a -= 1.1 * c.sp; else b += 1.1 * c.sp; }
        double ya = y0 + (a - x0) * slope + (l - 1) * dy, yb = y0 + (b - x0) * slope + (l - 1) * dy, t = up ? th : -th; QPainterPath p; double e = .06 * c.sp; p.moveTo(a - e, ya); p.lineTo(b + e, yb); p.lineTo(b + e, yb + t); p.lineTo(a - e, ya + t); p.closeSubpath(); c.path(p); i = j + 1; }
}
struct Lanes { QList<QList<QPair<double, double>>> rows; int place(double a, double b) { for (int i = 0;; ++i) { if (i == rows.size()) rows << QList<QPair<double, double>>{}; bool ok = true; for (auto &r : rows[i]) if (a < r.second + 4 && b > r.first - 4) ok = false; if (ok) { rows[i] << qMakePair(a, b); return i; } } } };
struct LaneFx { double a, b; QString label; int kind; int glyph = 0; };  // 0 texto, 1 línea discontinua, 2 onda, 3 onda ancha, 4 glifo, 5 crescendo, 6 decrescendo

double prefixW(const Score &s, int i, bool sysStart, bool first, const LayoutOptions &o) {
    double w = .8; const auto &m = s.bars[i]; auto pk = i ? s.bars[i - 1].key : 0; bool clefCh = false; int naturals = m.key == 0 ? qAbs(pk) : 0;
    if (i) for (int t : o.tracks) for (auto &st : s.tracks[t].staves) if (i < st.bars.size() && st.bars[i].clef != st.bars[i - 1].clef) clefCh = true;
    if (sysStart) w += 3.6; else if (clefCh) w += 2.8; if (sysStart ? m.key != 0 : m.key != pk) w += (sysStart ? qAbs(m.key) : qMax(qAbs(m.key), naturals)) * 1.05 + .8;
    if (first || (i && (m.num != s.bars[i - 1].num || m.den != s.bars[i - 1].den))) w += m.num > 9 || m.den > 9 ? 3.8 : 2.6; if (m.repeatStart) w += 1.5; return w;
}
QList<Col> columns(const Score &s, int bar, const LayoutOptions &o, double &width) {
    std::map<qint64, Col> m; double end = s.barTicks(bar);
    for (int ti : o.tracks) { auto &t = s.tracks[ti]; for (auto &st : t.staves) if (bar < st.bars.size()) for (auto &v : st.bars[bar].voices) { double tick = 0, gr = 0; for (auto &b : v.beats) {
        if (b.grace) { gr += 1.9; continue; } auto &c = m[std::llround(tick)]; c.tick = tick; double l = .3 + gr, r = 1.5; gr = 0;
        if (std::any_of(b.notes.begin(), b.notes.end(), [](auto &n) { return !n.leftFinger.isEmpty(); })) l += .9; for (auto &n : b.notes) { if (t.showTab) { double w = fretText(n).size() * .72; l = qMax(l, w / 2); r = qMax(r, w / 2 + .7); } if (n.slide & (SlInBelow | SlInAbove)) l = qMax(l, 1.6); if (n.slide & (SlOutDown | SlOutUp)) r = qMax(r, 2.6); if (n.bend.on) r = qMax(r, 3.6); }
        if (t.showStd && !t.perc) { int acc = 0; for (auto &p : notePositions(t, st, st.bars[bar], b, s.bars[bar].key)) if (p.alt != theory::keyAlt(p.step % 7, s.bars[bar].key)) ++acc; if (acc) l += 1.25 * qMin(acc, 3); }
        if (b.dots) r += .8 * b.dots; for (auto &ly : b.lyrics) r = qMax(r, textW(ly, 11) / 7 + .8); if (b.arpeggio || b.brush) l += .9; if (!b.chord.isEmpty()) r = qMax(r, 4.5); c.left = qMax(c.left, l); c.right = qMax(c.right, r); tick += b.ticks(); } } }
    if (m.empty()) m[0] = Col{0}; QList<Col> cs; for (auto &p : m) cs << p.second; double x = 0;
    for (int i = 0; i < cs.size(); ++i) { x += i ? 0 : cs[0].left; cs[i].x = x; double dt = (i + 1 < cs.size() ? cs[i + 1].tick : qMax(end, cs[i].tick + 60)) - cs[i].tick; double adv = 3.1 * std::pow(qMax(30.0, dt) / 240, .48); x += qMax(adv, cs[i].right + (i + 1 < cs.size() ? cs[i + 1].left : .4)); }
    width = qMax(x, 7.0); return cs;
}
const char *dirText(const QString &j) { static const QHash<QString, const char *> h{{"DaCapo", "D.C."}, {"DaCapoAlCoda", "D.C. al Coda"}, {"DaCapoAlDoubleCoda", "D.C. al Double Coda"}, {"DaCapoAlFine", "D.C. al Fine"}, {"DaSegno", "D.S."}, {"DaSegnoAlCoda", "D.S. al Coda"}, {"DaSegnoAlDoubleCoda", "D.S. al Double Coda"}, {"DaSegnoAlFine", "D.S. al Fine"}, {"DaSegnoSegno", "D.S.S."}, {"DaSegnoSegnoAlCoda", "D.S.S. al Coda"}, {"DaSegnoSegnoAlDoubleCoda", "D.S.S. al Double Coda"}, {"DaSegnoSegnoAlFine", "D.S.S. al Fine"}, {"DaCoda", "To Coda"}, {"DaDoubleCoda", "To Double Coda"}}; return h.value(j, "D.C."); }

void chordDiagram(Ctx &c, const Chord &ch, double cx, double top) {
    const double w = 5 * c.sp * .62, cell = c.sp * .85; int n = qMax(4, int(ch.frets.size())); double x0 = cx - w / 2, dx = w / (n - 1);
    c.text(ch.name, cx, top - .9 * c.sp, 11, 0, true); if (ch.baseFret > 0) c.text(QString::number(ch.baseFret + 1), x0 - 3, top + cell * .9, 7.5, 1); else c.line(x0, top, x0 + w, top, .3 * c.sp);
    for (int i = 0; i <= 5; ++i) c.line(x0, top + i * cell, x0 + w, top + i * cell, .7, Ink::Line);
    for (int i = 0; i < n; ++i) { c.line(x0 + i * dx, top, x0 + i * dx, top + 5 * cell, .7, Ink::Line); int f = ch.frets.value(i, -1); if (f > 0) { QPainterPath p; p.addEllipse(QPointF(x0 + i * dx, top + (f - .5) * cell), .32 * c.sp, .32 * c.sp); c.path(p); } else c.text(f < 0 ? "×" : "○", x0 + i * dx, top - .2 * c.sp, 5.5); }
}
}  // namespace

Layout engrave(const Score &s, const LayoutOptions &opt) {
    Layout L; LayoutOptions o = opt; const double sp = L.sp; if (o.tracks.isEmpty() && !s.tracks.isEmpty()) o.tracks << 0; Ctx c{s, o, sp}; const int nb = s.bars.size(); L.barSystem = QList<int>(nb, 0); if (s.tracks.isEmpty()) { L.size = QSizeF(o.width, o.height); L.pages << QRectF(QPointF(), L.size); return L; }
    const double left = o.margin + (o.tracks.size() > 1 ? 34 : 10), usable = o.width - o.margin - left;
    // Encabezado
    c.out = &L.header; double y = o.margin; const double cx = o.width / 2, right = o.width - o.margin;
    if (!o.horizontal) { if (!s.title.isEmpty()) { c.text(s.title, cx, y + 26, 30, 0, true, false, Ink::Normal, true); y += 40; } if (!s.subtitle.isEmpty()) { c.text(s.subtitle, cx, y + 8, 14, 0, false, true, Ink::Normal, true); y += 20; } if (!s.artist.isEmpty()) { c.text(s.artist, cx, y + 10, 15, 0, false, false, Ink::Normal, true); y += 20; } if (!s.album.isEmpty()) { c.text(s.album, cx, y + 8, 12, 0, false, false, Ink::Faint, true); y += 16; }
        double yc = y; if (!s.words.isEmpty() && s.words == s.music) c.text("Letra y música: " + s.words, right, yc + 6, 10.5, 1); else { if (!s.wordsMusic.isEmpty()) c.text("Letra y música: " + s.wordsMusic, right, yc + 6, 10.5, 1); if (!s.words.isEmpty()) { c.text("Letra: " + s.words, right, yc + 6, 10.5, 1); yc += 14; } if (!s.music.isEmpty()) c.text("Música: " + s.music, right, yc + 6, 10.5, 1); }
        auto &t0 = s.tracks[o.tracks[0]]; auto &st0 = t0.staves[0]; if (st0.stringed()) { QString tn = theory::tuningName(st0.tuning); if (tn != "Estándar" && tn != "Bajo estándar") { QStringList nn; for (int m : st0.tuning) nn << theory::noteName(m, true); c.text("Afinación: " + tn + (tn.contains(' ') && tn == nn.join(' ') ? QString() : " (" + nn.join(' ') + ")"), o.margin, y + 6, 10.5, -1); y += 14; } if (st0.capo) { c.text(QString("Cejilla en el traste %1").arg(st0.capo), o.margin, y + 6, 10.5, -1); y += 14; } }
        y = qMax(y, yc);
        // Acordes que usa la primera pista, en orden de aparición
        if (o.chordsTop) { QStringList used; for (auto &b : st0.bars) for (auto &v : b.voices) for (auto &be : v.beats) if (!be.chord.isEmpty() && st0.chords.contains(be.chord) && !used.contains(be.chord)) { const auto f = st0.chords[be.chord].frets; if (std::any_of(f.begin(), f.end(), [](int x) { return x >= 0; })) used << be.chord; }
            QStringList seen; QList<Chord> list; for (auto &id : used) { const auto ch = st0.chords[id]; QString k = ch.name + QString::number(ch.baseFret); for (int f : ch.frets) k += "," + QString::number(f); if (!seen.contains(k)) { seen << k; list << ch; } }
            const int per = qMax(1, int((o.width - 2 * o.margin) / 62)); if (!list.isEmpty()) y += 34; for (int i = 0; i < list.size(); ++i) { const int inRow = qMin(per, int(list.size()) - i / per * per); if (i && i % per == 0) y += 62; chordDiagram(c, list[i], cx + (i % per - (inRow - 1) / 2.0) * 62, y); } if (!list.isEmpty()) y += 5 * sp * .85 + 4; }
        y += 26; }
    // Medidas y cortes de sistema
    QList<QList<Col>> cols(nb); QList<double> cw(nb); for (int i = 0; i < nb; ++i) cols[i] = columns(s, i, o, cw[i]);
    double pageTop = 0; if (o.paged) L.pages << QRectF(0, 0, o.width, o.height);
    for (int first = 0; first < nb;) {
        int last = first; double w = 0, fixed = 0; for (int i = first; i < nb; ++i) { double pre = prefixW(s, i, i == first, i == 0, o) * sp, need = pre + cw[i] * sp + .8 * sp; if (!o.horizontal && i > first && w + fixed + need > usable * 1.02) break; fixed += pre + .8 * sp; w += cw[i] * sp; last = i; }
        double k = o.horizontal ? 1.15 : (usable - fixed) / w; if (!o.horizontal && last == nb - 1 && k > 1.35) k = 1.2;
        System sys; double x = left; QHash<int, double> pre;
        for (int i = first; i <= last; ++i) { BarPos b; b.bar = i; b.x = x; double p = prefixW(s, i, i == first, i == 0, o) * sp; pre[i] = p; b.content = x + p; b.w = p + cw[i] * sp * k + .8 * sp; for (auto &q : cols[i]) b.ticks << qMakePair(q.tick, b.content + q.x * sp * k); b.ticks << qMakePair(s.barTicks(i), x + b.w); x += b.w; sys.bars << b; L.barSystem[i] = L.systems.size(); }
        const double xr = x; double cy = 0; bool firstStaff = true; QList<Item> items;
        auto X = [&](const BarPos &b, double t) { for (auto &q : b.ticks) if (std::abs(q.first - t) < .75) return q.second; return b.ticks.last().second; };
        for (int ti : o.tracks) for (int si = 0; si < s.tracks[ti].staves.size(); ++si) {
            const Track &t = s.tracks[ti]; const Staff &st = t.staves[si]; StaffPos pos{ti, si}; pos.strings = st.tuning.size(); const bool tab = t.showTab && st.stringed(), std_ = t.showStd || !tab; const double stave0 = cy; QList<Item> up, stdI, tabI; double sMin = 0, sMax = 4 * sp;  // extensión del pentagrama
            QList<LaneFx> fx; struct Dy { double x; int cp; }; QList<Dy> dyn; double bendH = 0; int maxLyr = 0; int prevDyn = -1; if (first > 0) for (auto &b : st.bars.value(first - 1).voices.value(0).beats) prevDyn = b.dyn;
            struct Open { double x = 0, y = 0; int slide = 0; bool hopo = false, tie = false, has = false; int fret = 0; }; QHash<int, Open> tabO, stdO; if (first > 0) for (int v = 0; v < 4; ++v) for (auto &b : st.bars.value(first - 1).voices.value(v).beats) for (auto &n : b.notes) { Open op{left + prefixW(s, first, true, false, o) * sp - 1.4 * sp, 0, n.slide & 3, n.hopoOrigin, n.tieOrigin, true, n.fret}; tabO[n.string * 4 + v] = op; }
            for (auto &bp : sys.bars) {
                const int i = bp.bar; if (i >= st.bars.size()) continue; const Bar &bar = st.bars[i]; const MasterBar &m = s.bars[i]; double px = bp.x + .8 * sp; const bool ss = i == first;
                bool multi = false; for (int v = 1; v < 4; ++v) for (auto &b : bar.voices.value(v).beats) multi |= !b.rest();
                // Prefijo: clave, armadura, compás
                c.out = &stdI; auto clef = [&](double sc) { if (bar.clef == "Neutral") c.g(0xE069, px, 2 * sp, sc); else if (bar.clef == "F4") c.g(0xE062, px, sp, sc); else if (bar.clef == "C3") c.g(0xE05C, px, 2 * sp, sc); else if (bar.clef == "C4") c.g(0xE05C, px, sp, sc); else c.g(0xE050, px, 3 * sp, sc); };
                bool clefCh = i && !ss && [&] { for (int q : o.tracks) for (auto &z : s.tracks[q].staves) if (i < z.bars.size() && z.bars[i].clef != z.bars[i - 1].clef) return true; return false; }();
                if (ss) { clef(1); px += 3.6 * sp; } else if (clefCh) { if (bar.clef != st.bars[i - 1].clef) clef(.75); px += 2.8 * sp; }
                int pk = i ? s.bars[i - 1].key : 0; if (ss ? m.key != 0 : m.key != pk) { int n = m.key ? qAbs(m.key) : qAbs(pk), ref = m.key ? m.key : pk; static const int sh[] = {38, 35, 39, 36, 33, 37, 34}, flt[] = {34, 37, 33, 36, 32, 35, 31}; int off = bar.clef == "F4" ? -2 : bar.clef == "C3" ? -1 : bar.clef == "C4" ? 1 : 0; int bot = 30; if (!t.perc) for (int q = 0; q < n; ++q) { int step = (ref > 0 ? sh[q] : flt[q]) + off; c.g(m.key == 0 ? 0xE261 : ref > 0 ? 0xE262 : 0xE260, px + q * 1.05 * sp, (4 - (step - bot) * .5) * sp); } px += (qMax(ss ? 0 : (m.key == 0 ? qAbs(pk) : 0), qAbs(m.key)) * 1.05 + .8) * sp; }
                if (i == 0 || m.num != s.bars[i - 1].num || m.den != s.bars[i - 1].den) { auto ts = [&](double yt, double g, double sc) { double wide = m.num > 9 || m.den > 9 ? 3.2 : 1.8; auto num = [&](int n, double yy) { QString z = QString::number(n); double w = 0; for (QChar q : z) w += gw(0xE080 + q.digitValue()) * sc; double xx = px + (wide * sp - w * sp) / 2; for (QChar q : z) { c.g(0xE080 + q.digitValue(), xx, yy, sc); xx += gw(0xE080 + q.digitValue()) * sp * sc; } }; num(m.num, yt); num(m.den, yt + g); }; if (std_) ts(sp, 2 * sp, 1); else { c.out = &tabI; double h = (st.tuning.size() - 1) * TabGap; ts((h / 2 - 1.1) * sp, 2.2 * sp, 1.1); c.out = &stdI; } px += (m.num > 9 || m.den > 9 ? 3.8 : 2.6) * sp; }
                if (tab && ss) { c.out = &tabI; double h = (st.tuning.size() - 1) * TabGap * sp; double sz = qMin(1.0, h / sp / 7.5); QStringList q{"T", "A", "B"}; for (int z = 0; z < 3; ++z) c.text(q[z], bp.x + 1.9 * sp, h / 2 + (z - 1) * 2.1 * sp * sz + .75 * sp * sz, 14 * sz, 0, true); }
                // Símbolos de repetición de compás
                if (bar.simile == "Simple" || bar.simile == "FirstOfDouble") { double mx = (bp.content + bp.x + bp.w) / 2; c.out = &stdI; c.g(bar.simile == "Simple" ? 0xE500 : 0xE501, mx - sp, 2 * sp); if (tab) { c.out = &tabI; c.g(0xE500, mx - sp, (st.tuning.size() - 1) * TabGap * sp / 2); } }
                QHash<int, int> accState;
                if (!bar.ottavia.isEmpty()) { bool joined = false; for (auto &f : fx) if (f.kind == 1 && f.label == bar.ottavia && f.b > bp.x - 12) { f.b = bp.x + bp.w - 5; joined = true; } if (!joined) fx << LaneFx{bp.content - 4, bp.x + bp.w - 5, bar.ottavia, 1}; }
                auto atTick = [&](double tk) { for (int q = 0; q + 1 < bp.ticks.size(); ++q) if (tk < bp.ticks[q + 1].first) { auto &a = bp.ticks[q], &z = bp.ticks[q + 1]; return a.second + (z.second - a.second) * qMax(0.0, tk - a.first) / qMax(1.0, z.first - a.first); } return bp.ticks.last().second - sp; };
                double lastF = -99; for (auto &f : m.fermatas) { const double q = atTick(PPQ * 4 * f.num / f.den); if (std::abs(q - lastF) < 2) continue; lastF = q; fx << LaneFx{q - 7, q + 7, {}, 4, f.type == "Short" ? 0xE4C4 : f.type == "Long" ? 0xE4C6 : 0xE4C0}; }
                if (si == 0) for (auto &sc : t.soundChanges) if (sc.bar == i) { const QString nm = t.sounds[sc.sound].name.left(26); const double q = atTick(sc.pos * m.ticks()); fx << LaneFx{q - 5, q + textW(nm, 8.5), nm, 0}; }
                for (int vi = 0; vi < 4 && vi < bar.voices.size(); ++vi) {
                    const Voice &v = bar.voices[vi]; bool content = false; for (auto &b : v.beats) content |= !b.rest(); if (vi && !content) continue; double tick = 0; QList<double> bx(v.beats.size()), bt(v.beats.size()); QList<QList<NotePos>> np(v.beats.size());
                    for (int bi = 0; bi < v.beats.size(); ++bi) { auto &b = v.beats[bi]; if (b.grace) { int g = 1; while (bi + g < v.beats.size() && v.beats[bi + g].grace) ++g; bx[bi] = X(bp, tick) - (g * 1.9 + .2) * sp; } else bx[bi] = X(bp, tick); bt[bi] = tick; tick += b.ticks(); np[bi] = notePositions(t, st, bar, b, m.key); }
                    bool wrong = !s.anacrusis || i > 0; wrong = wrong && !m.freeTime && std::abs(tick - m.ticks()) > 1 && content && i != o.editingBar && bar.simile.isEmpty(); if (vi == 0 && wrong) { c.out = &stdI; c.line(bp.x + 2, -1.1 * sp, bp.x + bp.w - 2, -1.1 * sp, 1.6, Ink::Error); }
                    for (int bi = 0; bi < v.beats.size(); ++bi) {
                        auto &b = v.beats[bi]; const double xb = bx[bi], sc = b.grace ? .62 : 1; double endx = bp.x + bp.w; for (int q = bi + 1; q < v.beats.size(); ++q) if (!v.beats[q].grace) { endx = bx[q]; break; }
                        L.beats << BeatPos{{ti, si, i, vi, bi}, xb, endx, bt[bi], int(L.systems.size())};
                        // --- Pentagrama
                        c.out = &stdI; if (b.rest() && !b.grace) { if (vi == 0 || content) { double ry = (multi ? (vi ? 3.5 : .5) : 2); bool whole = v.beats.size() == 1 && !content; int cp = whole ? 0xE4E3 : restCp(b.dur); double rx = whole ? (bp.content + bp.x + bp.w) / 2 - .6 * sp : xb - .5 * sp; if (!(vi && whole) && !(i < st.bars.size() && !bar.simile.isEmpty())) { double yy = cp == 0xE4E3 ? (ry - 1) * sp : ry * sp; c.g(cp, rx, yy); if (!whole) for (int d = 0; d < b.dots; ++d) c.g(0xE1E7, rx + (1.6 + d * .7) * sp, (ry - .5) * sp); if (!std_ && tab) { c.out = &tabI; c.g(cp, rx, (st.tuning.size() - 1) * TabGap * sp / 2 - (cp == 0xE4E3 ? sp * .5 : 0)); c.out = &stdI; } } } }
                        double accX = xb - .85 * sp * sc, lastY = 99; int accN = 0; bool shifted = false; QList<QPair<QString, double>> lh;
                        for (auto &p : np[bi]) { bool sh = std::abs(lastY - p.y) < .6 && !shifted; double nx = xb - gw(p.cp) / 2 * sp * sc + (sh ? 1.1 * sp * sc : 0); shifted = sh; lastY = p.y; double yy = p.y * sp;
                            c.g(p.cp, nx, yy, sc); sMin = qMin(sMin, yy - sp); sMax = qMax(sMax, yy + sp); for (double ly = -1; ly >= p.y - .01; ly -= 1) c.line(xb - 1.05 * sp * sc, ly * sp, xb + 1.05 * sp * sc, ly * sp, .9); for (double ly = 5; ly <= p.y + .01; ly += 1) c.line(xb - 1.05 * sp * sc, ly * sp, xb + 1.05 * sp * sc, ly * sp, .9);
                            if (!t.perc && !p.n->tieDest) { int prev = accState.value(p.step, theory::keyAlt(p.step % 7, m.key)); if (prev != p.alt) { static const int ac[] = {0xE264, 0xE260, 0xE261, 0xE262, 0xE263}; c.g(ac[p.alt + 2], accX - (1.15 * (accN % 3) + .95) * sp * sc, yy, sc); ++accN; accState[p.step] = p.alt; } }
                            if (!p.n->leftFinger.isEmpty()) lh << qMakePair(leftFinger(p.n->leftFinger), yy);
                            if (p.n->ghost) { c.text("(", nx - .4 * sp, yy + .65 * sp, 13); c.text(")", nx + 1.55 * sp, yy + .65 * sp, 13); } for (int d = 0; d < b.dots; ++d) c.g(0xE1E7, xb + (1.05 + d * .65) * sp, (std::floor(p.y) == p.y ? p.y - .5 : p.y) * sp);
                            int k2 = p.n->string >= 0 ? p.n->string * 4 + vi : 1000 + (t.perc ? p.n->artic : p.midi) * 4 + vi; auto it = stdO.find(k2); if (it != stdO.end() && ((p.n->tieDest && it->tie) || (it->hopo && p.n->hopoDest) || (it->slide & 3))) { bool low = vi == 1 || (!multi && p.y > 2); if (it->slide & 3) c.line(it->x + .9 * sp, it->y, xb - .9 * sp, yy, 1.1); if (!(it->slide == SlShift)) c.arc(it->x + .5 * sp, xb - .5 * sp, (low ? qMax(it->y, yy) + .8 * sp : qMin(it->y, yy) - .8 * sp), (low ? 1 : -1) * qMin(1.2, .5 + (xb - it->x) / sp * .05) * sp); }
                            stdO[k2] = Open{xb, yy, p.n->slide & 3, p.n->hopoOrigin, p.n->tieOrigin, true, p.n->fret}; }
                        for (auto &q : lh) c.text(q.first, accX - (accN ? 1.15 * qMin(accN, 3) + .3 : .3) * sp, q.second + .42 * sp, 7.5, 1);
                        // --- Tablatura
                        if (tab) { c.out = &tabI; for (auto &n : b.notes) { if (n.string < 0 || n.string >= pos.strings) continue; double yy = (pos.strings - 1 - n.string) * TabGap * sp; const int kk = n.string * 4 + vi; Open prev = tabO.value(kk); bool hide = n.tieDest && bi != 0; QString ft = fretText(n); if (n.tieDest && bi == 0 && !n.ghost) ft = "(" + ft + ")"; double fw = textW(ft, 11.5 * sc) + 2;
                                if (!hide) { c.rect(xb - fw / 2, yy - .7 * sp, fw, 1.4 * sp, Ink::Paper); c.text(ft, xb, yy + .58 * sp * sc, 11.5 * sc, 0, false, false, vi ? Ink::Accent : n.tieDest ? Ink::Faint : Ink::Normal); }
                                if (!std_ && !n.leftFinger.isEmpty()) c.text(leftFinger(n.leftFinger), xb - fw / 2 - 1, yy - .25 * sp, 6.5, 1);
                                if (prev.has) { double a = prev.x + 5.5, z = xb - fw / 2 - 1; if (n.tieDest && prev.tie) c.arc(prev.x + 2, xb - 2, yy + .75 * sp, .7 * sp); else { if ((prev.slide & 3) && z > a) { double d = (n.fret >= prev.fret ? .45 : -.45) * sp; c.line(a, yy + d, z, yy - d, 1.1); } const bool ho = prev.hopo && n.hopoDest; if (ho || (prev.slide & SlLegato)) { c.arc(prev.x, xb, yy - .75 * sp, -.75 * sp); if (ho) c.text(n.fret > prev.fret ? "H" : "P", (prev.x + xb) / 2, yy - 1.5 * sp, 6.5, 0, true, false, Ink::Faint); } } }
                                double r = xb + fw / 2; if (n.slide & SlOutDown) c.line(r, yy - .1 * sp, r + 1.4 * sp, yy + .65 * sp, 1.1); if (n.slide & SlOutUp) c.line(r, yy + .1 * sp, r + 1.4 * sp, yy - .65 * sp, 1.1); double l = xb - fw / 2; if (n.slide & SlInBelow) c.line(l - 1.3 * sp, yy + .65 * sp, l, yy + .1 * sp, 1.1); if (n.slide & SlInAbove) c.line(l - 1.3 * sp, yy - .65 * sp, l, yy - .1 * sp, 1.1);
                                if (n.bend.on) { const int bn = &n - b.notes.constData(); int over = 0; for (int q = 0; q < bn; ++q) over += b.notes[q].bend.on; const double ly = over * 1.25 * sp; bendH = qMax(bendH, 3.4 * sp + ly); const bool held = n.tieDest || (n.hopoDest && prev.has); auto &q = n.bend; double top = -2.2 * sp, bx1 = r + .2 * sp, bx2 = qMin(bx1 + 2.2 * sp, qMax(bx1 + 1.2 * sp, endx - .8 * sp)); auto lab = [](double v) { int qn = qRound(v / 25); int w = qn / 4, f = qn % 4; static const char *fr[] = {"", "¼", "½", "¾"}; if (w == 1 && !f) return QString("full"); return (w ? QString::number(w) : QString()) + QString::fromUtf8(fr[f]); };
                                    auto head = [&](double hx, double hy, bool upw) { QPainterPath p; double d = upw ? 1 : -1; p.moveTo(hx, hy); p.lineTo(hx - .4 * sp, hy + d * .8 * sp); p.lineTo(hx + .4 * sp, hy + d * .8 * sp); p.closeSubpath(); c.path(p); };
                                    double pk = q.peak(); if (q.origin >= pk - 1 && pk > 0) { if (!held) { c.line(xb, yy - .8 * sp, xb, top, 1); head(xb, top, true); c.text(lab(q.origin), xb, top - .3 * sp - ly, 8.5); } } else if (pk > 0) { QPainterPath p; p.moveTo(bx1, yy); p.quadTo(bx2, yy, bx2, top + .7 * sp); c.path(p, 1); head(bx2, top, true); c.text(lab(pk), bx2, top - .3 * sp - ly, 8.5); }
                                    if (q.dest < pk - 1) { double x0 = q.origin >= pk - 1 ? xb : bx2, x3 = qMin(x0 + 2 * sp, qMax(x0 + sp, endx - .3 * sp)); QPainterPath p; p.moveTo(x0, top + .1 * sp); p.quadTo(x3, top, x3, yy - .8 * sp); c.path(p, 1); head(x3, yy - .4 * sp, false); if (q.dest > 1) c.text(lab(q.dest), x3 + .4 * sp, yy - 1.2 * sp, 7.5, -1); } }
                                tabO[kk] = Open{xb, yy, n.slide & 3, n.hopoOrigin, n.tieOrigin, true, n.fret}; }
                            if (b.rest()) for (int q = 0; q < pos.strings; ++q) tabO.remove(q * 4 + vi);
                            if (b.brush || b.arpeggio) { int lo = 99, hi = -1; for (auto &n : b.notes) { lo = qMin(lo, n.string); hi = qMax(hi, n.string); } if (hi >= 0) { double y1 = (pos.strings - 1 - hi) * TabGap * sp - .8 * sp, y2 = (pos.strings - 1 - lo) * TabGap * sp + .8 * sp, xx = xb - 1.5 * sp; bool down = b.brush == 1 || b.arpeggio == 1; if (b.brush) c.line(xx, y1, xx, y2, 1.1); else { QPainterPath p; p.moveTo(xx, y1); int q = 1; for (double yv = y1; yv < y2 - 2; yv += .7 * sp, q = -q) p.quadTo(xx + q * .5 * sp, yv + .35 * sp, xx, yv + .7 * sp); c.path(p, 1.1); } QPainterPath p; double hy = down ? y1 : y2, d = down ? 1 : -1; p.moveTo(xx, hy - d * .5 * sp); p.lineTo(xx - .4 * sp, hy + d * .4 * sp); p.lineTo(xx + .4 * sp, hy + d * .4 * sp); p.closeSubpath(); c.path(p); } }
                        }
                        // --- Efectos en franjas
                        bool pm = false, lr = false, vb = false, vbw = false, tapd = false, lht = false; for (auto &n : b.notes) { pm |= n.palmMute; lr |= n.letRing; vb |= n.vibrato == 1; vbw |= n.vibrato == 2; tapd |= n.tapped; lht |= n.lhTap; if (n.trill >= 0) fx << LaneFx{xb - 4, endx - 6, "tr", 7}; if (n.harm > Harm::Natural) fx << LaneFx{xb - 8, xb + 10, n.harm == Harm::Artificial ? "A.H." : n.harm == Harm::Pinch ? "P.H." : n.harm == Harm::Tap ? "T.H." : n.harm == Harm::Semi ? "S.H." : "Fdbk.", 0}; if (n.accent & (AcNormal | AcHeavy) || n.accent & AcStaccato) if (&n == &b.notes.first()) fx << LaneFx{xb - 5, xb + 5, {}, 4, n.accent & AcHeavy ? 0xE4AC : n.accent & AcNormal ? 0xE4A0 : 0xE4A2};
                            if (!n.ornament.isEmpty()) fx << LaneFx{xb - 7, xb + 7, {}, 4, n.ornament == "Turn" ? 0xE567 : n.ornament == "InvertedTurn" ? 0xE568 : n.ornament == "UpperMordent" ? 0xE56C : 0xE56D}; }
                        { QList<const Note *> rf; for (auto &n : b.notes) if (!n.rightFinger.isEmpty()) rf << &n; std::sort(rf.begin(), rf.end(), [](auto *x, auto *y) { return x->string < y->string; }); for (auto *n : rf) fx << LaneFx{xb - 3, xb + 4, n->rightFinger.toLower(), 0}; }
                        auto merge = [&](const QString &lbl, int kind) { for (int q = fx.size() - 1; q >= 0; --q) if (fx[q].label == lbl && fx[q].kind == kind && fx[q].b >= xb - 14) { fx[q].b = endx - 6; return; } fx << LaneFx{xb - 5, kind == 1 ? qMax(xb + 12, endx - 6) : endx - 6, lbl, kind}; };
                        if (pm) merge("P.M.", 1); if (lr) merge("let ring", 1); if (vb || b.barVibrato == 1) merge({}, 2); if (vbw || b.barVibrato == 2) merge("\x01", 3); if (b.barre) merge(barreText(b), 1); if (b.golpe) { fx << LaneFx{xb - 5, xb + 5, {}, 4, 0xE842}; if (b.golpe == 2) fx << LaneFx{xb - 3, xb + 4, "p", 0}; } if (b.hairpin) merge(b.hairpin == 1 ? "\x02" : "\x03", b.hairpin == 1 ? 5 : 6);
                        if (tapd) fx << LaneFx{xb - 5, xb + 5, "T", 0}; if (lht) fx << LaneFx{xb - 5, xb + 5, "ⓣ", 0}; if (b.slap) fx << LaneFx{xb - 5, xb + 5, "S", 0}; if (b.pop) fx << LaneFx{xb - 5, xb + 5, "P", 0}; if (b.pick) fx << LaneFx{xb - 5, xb + 5, {}, 4, b.pick == 1 ? 0xE610 : 0xE612}; if (b.fade) fx << LaneFx{xb - 5, xb + 14, b.fade == 1 ? "<" : b.fade == 2 ? ">" : "<>", 0}; if (b.wah) fx << LaneFx{xb - 5, xb + 14, b.wah == 1 ? "wah o" : "wah +", 0}; if (!b.rasgueado.isEmpty()) fx << LaneFx{xb - 5, xb + 22, "rasg.", 0}; if (!b.ottavia.isEmpty()) merge(b.ottavia, 1);
                        if (b.whammy.on) { auto &w = b.whammy; QString z; for (double q : {w.origin, w.middle, w.dest}) { QString one = QString::number(q / 50 / 1.0, 'g', 2); if (z.isEmpty() || !z.endsWith(one)) z += (z.isEmpty() ? "" : " → ") + one; } fx << LaneFx{xb - 5, xb + textW("w/bar " + z, 8.5), "w/bar " + z, 0}; }
                        if (!b.grace && vi == 0 && !b.rest() && b.dyn != prevDyn) { static const int d[] = {0xE52A, 0xE52B, 0xE520, 0xE52C, 0xE52D, 0xE522, 0xE52F, 0xE530}; if (prevDyn >= 0 || b.dyn != 5) dyn << Dy{xb, d[qBound(0, b.dyn, 7)]}; prevDyn = b.dyn; }
                        maxLyr = qMax(maxLyr, int(b.lyrics.size())); while (maxLyr && [&] { for (auto &q : st.bars[i].voices[vi].beats) if (q.lyrics.size() >= maxLyr && !q.lyrics[maxLyr - 1].isEmpty()) return false; return b.lyrics.size() >= maxLyr && b.lyrics[maxLyr - 1].isEmpty(); }()) --maxLyr;
                        // --- Sobre el sistema: texto y acordes
                        c.out = &up; if (!b.chord.isEmpty() && st.chords.contains(b.chord)) chordDiagram(c, st.chords[b.chord], xb, -5.6 * sp); if (!b.text.isEmpty()) c.text(b.text, xb - 4, b.chord.isEmpty() ? -.6 * sp : -9 * sp, 10, -1, false, true); if (b.tremolo && !b.rest() && std_) { c.out = &stdI; }
                    }
                    // --- Plicas y barras
                    auto groups = beamGroups(v, m); auto stem = [&](const QList<int> &g) {
                        c.out = &stdI; double sum = 0; int cnt = 0; for (int q : g) for (auto &p : np[q]) { sum += p.y - 2; ++cnt; } bool upS = multi ? vi % 2 == 0 : t.perc ? sum > -100 : sum / qMax(1, cnt) >= .01; if (v.beats[g[0]].dur == 1) return; QList<double> xs; QList<int> lv; double off = upS ? .57 * sp : -.57 * sp; auto ext = [&](int q, bool hi) { return (hi ? np[q].last().y : np[q].first().y) * sp; };
                        for (int q : g) { xs << bx[q] + off; lv << levels(v.beats[q].dur); } double y0 = ext(g.first(), upS), y1 = ext(g.last(), upS), sl = g.size() > 1 ? qBound(-.9 * sp, (y1 - y0) * .5, .9 * sp) / qMax(1.0, xs.last() - xs.first()) : 0, len = (3.2 + qMax(0, *std::max_element(lv.begin(), lv.end()) - 2) * .8) * sp, base = upS ? 1e9 : -1e9; for (int q = 0; q < g.size(); ++q) { double e = ext(g[q], upS) + (upS ? -len : len) - (xs[q] - xs[0]) * sl; base = upS ? qMin(base, e) : qMax(base, e); }
                        for (int q = 0; q < g.size(); ++q) { double tip = base + (xs[q] - xs[0]) * sl; c.line(xs[q], ext(g[q], !upS) + (upS ? -.15 : .15) * sp, xs[q], tip, .13 * sp); sMin = qMin(sMin, tip - .3 * sp); sMax = qMax(sMax, tip + .3 * sp); int tr = v.beats[g[q]].tremolo; if (tr) { double my = (ext(g[q], upS) + tip) / 2; c.g(0xE220 + levels(tr) - 1, xs[q], my, 1); } }
                        if (g.size() == 1 && lv[0]) c.g((upS ? 0xE240 : 0xE241) + (qMin(lv[0], 5) - 1) * 2, xs[0] - (upS ? .06 * sp : .06 * sp), base); else beams(c, xs, lv, xs[0], base, sl, upS); };
                    for (auto &g : groups) stem(g); c.out = &stdI; for (int bi = 0; bi < v.beats.size(); ++bi) if (v.beats[bi].grace && !np[bi].isEmpty()) { double gx = bx[bi] + .36 * sp, gy = np[bi].last().y * sp; c.line(gx, np[bi].first().y * sp, gx, gy - 2.3 * sp, .8); c.g(0xE240, gx, gy - 2.3 * sp, .62); if (v.beats[bi].grace == 1) c.line(gx - .5 * sp, gy - 1 * sp, gx + .9 * sp, gy - 2 * sp, .8); sMin = qMin(sMin, gy - 2.6 * sp); }
                    if (!std_ && tab) { c.out = &tabI; double by = (pos.strings - 1) * TabGap * sp + (vi ? 1.0 : 1.0) * sp; if (vi == 0) for (auto &g : groups) { if (v.beats[g[0]].dur == 1) continue; QList<double> xs; QList<int> lv; for (int q : g) { xs << bx[q]; lv << levels(v.beats[q].dur); c.line(bx[q], by + (v.beats[q].dur == 2 ? 1.2 * sp : 0), bx[q], by + 2.6 * sp, .13 * sp); for (int d = 0; d < v.beats[q].dots; ++d) c.g(0xE1E7, bx[q] + (.5 + d * .6) * sp, by + 1.8 * sp); } if (g.size() == 1 && lv[0]) c.g(0xE241 + (qMin(lv[0], 5) - 1) * 2, xs[0] - .06 * sp, by + 2.6 * sp, .8); else beams(c, xs, lv, xs[0], by + 2.6 * sp, 0, false); } }
                    if (vi == 0 || content) for (auto &g : tupletGroups(v)) { auto &b0 = v.beats[g.first]; c.out = std_ ? &stdI : &tabI; double ty = std_ ? qMin(sMin, 0.0) - 1.1 * sp : (pos.strings - 1) * TabGap * sp + 5.2 * sp, a = bx[g.first] - .6 * sp, z = bx[g.second] + .6 * sp, mx = (a + z) / 2; QString q = QString::number(b0.tn); if (!((b0.tn == 3 && b0.td == 2) || (b0.tn >= 5 && b0.tn <= 7 && b0.td == 4) || b0.td == 8)) q += ":" + QString::number(b0.td); double hw = textW(q, 8) / 2 + 3; c.text(q, mx, ty + .4 * sp, 8, 0, false, true); if (z - a > hw * 2 + 4) { c.line(a, ty, mx - hw, ty, .8); c.line(mx + hw, ty, z, ty, .8); c.line(a, ty - .4, a, ty + .5 * sp, .8); c.line(z, ty - .4, z, ty + .5 * sp, .8); } if (std_) sMin = qMin(sMin, ty - .4 * sp); }
                }
                // Líneas y barras de compás
                auto barline = [&](QList<Item> &I, double h, bool dots) { c.out = &I; double r = bp.x + bp.w; auto dd = [&](double dx) { double mid = h / 2, d = dots ? sp * .5 : sp * TabGap * .5; for (int q : {-1, 1}) { QPainterPath p; p.addEllipse(QPointF(dx, mid + q * d), .26 * sp, .26 * sp); c.path(p); } };
                    if (m.repeatEnd || i == nb - 1) { c.line(r - .25 * sp, 0, r - .25 * sp, h, .5 * sp); c.line(r - .95 * sp, 0, r - .95 * sp, h, 1.1); if (m.repeatEnd) dd(r - 1.55 * sp); } else if (m.doubleBar) { c.line(r, 0, r, h, 1.1); c.line(r - .5 * sp, 0, r - .5 * sp, h, 1.1); } else c.line(r, 0, r, h, 1.1, m.freeTime ? Ink::Faint : Ink::Normal);
                    if (m.repeatStart) { double l = ss || pre[i] > 3 * sp ? bp.content - 2.1 * sp : bp.x; c.line(l + .25 * sp, 0, l + .25 * sp, h, .5 * sp); c.line(l + .95 * sp, 0, l + .95 * sp, h, 1.1); dd(l + 1.55 * sp); } };
                if (std_) barline(stdI, 4 * sp, true); if (tab) barline(tabI, (pos.strings - 1) * TabGap * sp, false);
            }
            // Encima del primer pentagrama: sección, tempo, casillas
            double upH = 0; for (auto &u : up) upH = qMax(upH, -(u.kind == Item::Text ? u.y - u.size : qMin(u.y, u.path.isEmpty() ? u.y : u.path.boundingRect().top()))); QList<Item> head; double headH = 0;
            if (firstStaff) { c.out = &head; for (auto &bp : sys.bars) { auto &m = s.bars[bp.bar]; double bx0 = bp.x + (bp.bar == first ? 0 : 2), yb = -.4 * sp; c.text(QString::number(bp.bar + 1), bp.x + 2, -.2 * sp, 7.5, -1, false, false, Ink::Faint); bool any = false; double tx = bx0 + 14;
                    if (m.endings) { double ey = -3.1 * sp; bool prevSame = bp.bar > first && s.bars[bp.bar - 1].endings == m.endings; QStringList q; for (int z = 0; z < 8; ++z) if (m.endings & 1 << z) q << QString::number(z + 1); c.line(bp.x, ey, bp.x + bp.w - 2, ey, 1); if (!prevSame) { c.line(bp.x, ey, bp.x, ey + 1.8 * sp, 1); c.text(q.join(", ") + ".", bp.x + 5, ey + 1.5 * sp, 9, -1); } if (m.repeatEnd) c.line(bp.x + bp.w - 2, ey, bp.x + bp.w - 2, ey + 1.8 * sp, 1); headH = qMax(headH, 3.6 * sp); any = true; }
                    if (m.repeatEnd > 2) { c.text(QString("×%1").arg(m.repeatEnd), bp.x + bp.w - 3, yb, 9.5, 1, true); headH = qMax(headH, 1.8 * sp); }
                    double y2 = any ? -4.2 * sp : -1.9 * sp;
                    for (auto &g : m.targets) { if (g.contains("Segno")) c.g(0xE047, tx, y2, .8); else if (g.contains("Coda")) c.g(0xE048, tx, y2, .8); else c.text(g, bp.x + bp.w - 4, y2, 10, 1, true, true); tx += 3 * sp; headH = qMax(headH, -y2 + 2.4 * sp); } for (auto &g : m.jumps) { c.text(dirText(g), bp.x + bp.w - 4, y2, 10, 1, true, true); headH = qMax(headH, -y2 + 1.8 * sp); }
                    if (m.hasSection) { QString q = m.sectionLetter.isEmpty() ? m.section : m.section.isEmpty() ? m.sectionLetter : m.sectionLetter + "  " + m.section; if (!q.isEmpty()) { c.text(q, tx, y2, 12.5, -1, true); tx += textW(q, 12.5, true) + 16; headH = qMax(headH, -y2 + 2 * sp); } }
                    for (auto &tp : s.tempos) if (tp.bar == bp.bar && tp.visible) { double txx = tp.pos > 0 ? L.sp * 0 + [&] { double tk = tp.pos * m.ticks(); for (int q = 0; q + 1 < bp.ticks.size(); ++q) if (tk <= bp.ticks[q + 1].first) { auto &a = bp.ticks[q], &z = bp.ticks[q + 1]; return a.second + (z.second - a.second) * (tk - a.first) / qMax(1.0, z.first - a.first); } return bp.x; }() : tx; double yy = y2 - (tp.pos > 0 && m.hasSection ? 0 : 0); if (!tp.text.isEmpty()) { c.text(tp.text, txx, yy, 11, -1, true); txx += textW(tp.text, 11, true) + 6; } static const int gl[] = {0xECA5, 0xECA7, 0xECA5, 0xECA5, 0xECA3, 0xECA3}; int un = qBound(0, tp.unit, 5); c.g(gl[un], txx, yy, .62); txx += 1.4 * sp; if (un == 3 || un == 5) { c.g(0xECB7, txx - 2, yy, .62); txx += 3; } QString q = "= " + QString::number(tp.bpm, 'g', 5); c.text(q, txx, yy, 10.5, -1); if (tp.pos <= 0) tx = txx + textW(q, 10.5) + 12; headH = qMax(headH, -y2 + 2 * sp); }
                    if (m.triplet != "NoTripletFeel" && (bp.bar == 0 || s.bars[bp.bar - 1].triplet != m.triplet)) { static const QHash<QString, QString> q{{"Triplet8th", "Swing (tresillo de corcheas)"}, {"Triplet16th", "Swing (tresillo de semicorcheas)"}, {"Dotted8th", "Corcheas con puntillo"}, {"Dotted16th", "Semicorcheas con puntillo"}, {"Scottish8th", "Scottish"}, {"Scottish16th", "Scottish 16"}}; c.text(q.value(m.triplet, m.triplet), tx, y2, 9, -1, false, true); headH = qMax(headH, -y2 + 2 * sp); } } }
            auto shift = [&](QList<Item> &I, double dy) { for (auto &i : I) { i.y += dy; if (i.kind == Item::Line) i.y2 += dy; if (i.kind == Item::Path) i.path.translate(0, dy); items << i; } };
            pos.top = cy; if (firstStaff) { cy += headH + sp; shift(head, cy - .2 * sp - (upH + (std_ ? -sMin : bendH)) * 0); }
            cy += upH; double upBase = cy; if (std_) { cy += -sMin + .8 * sp; upBase = cy + sMin; shift(up, upBase - .2 * sp); pos.stdY = cy; c.out = &items; for (int q = 0; q < 5; ++q) items.prepend([&] { Item z{Item::Line}; z.ink = Ink::Line; z.x = left; z.x2 = xr; z.y = z.y2 = cy + q * sp; z.size = .9; return z; }()); shift(stdI, cy); cy += sMax; }
            c.out = &items; if (!dyn.isEmpty()) { if (std_) { cy += 1.9 * sp; for (auto &d : dyn) c.g(d.cp, d.x - .8 * sp, cy, .9); cy += .4 * sp; } }
            if (maxLyr) { double y0 = cy + 1.8 * sp; for (auto &bp : sys.bars) { double tk = 0; for (auto &b : st.bars[bp.bar].voices[0].beats) { for (int q = 0; q < b.lyrics.size() && q < maxLyr; ++q) c.text(b.lyrics[q], X(bp, tk), y0 + q * 1.9 * sp, 11, 0, false, false, Ink::Normal, true); tk += b.ticks(); } } cy = y0 + (maxLyr - 1) * 1.9 * sp + .6 * sp; }
            Lanes lanes; QList<QPair<int, LaneFx>> placed; for (auto &f : fx) placed << qMakePair(lanes.place(f.a, qMax(f.b, f.a + textW(f.label, 8.5) + 2)), f); const double laneH = 1.7 * sp; auto drawLanes = [&](double base) { for (auto &p : placed) { auto &f = p.second; double yy = base - p.first * laneH; switch (f.kind) { case 0: c.text(f.label, f.a, yy, 8.5, -1); break; case 1: { double w = textW(f.label, 8.5); c.text(f.label, f.a, yy, 8.5, -1, false, f.label != "P.M."); for (double q = f.a + w + 4; q < f.b - 3; q += 7) c.line(q, yy - 3, qMin(q + 4, f.b), yy - 3, .9); if (f.b > f.a + w + 8) c.line(f.b, yy - 5.5, f.b, yy - .5, .9); break; } case 2: c.wave(f.a, f.b, yy - 3, .45); break; case 3: c.wave(f.a, f.b, yy - 3, .9); break; case 4: c.g(f.glyph, (f.a + f.b) / 2 - gw(f.glyph) / 2 * sp * .8, yy, .8); break; case 5: c.line(f.a, yy - 3, f.b, yy - 6, .9); c.line(f.a, yy - 3, f.b, yy, .9); break; case 6: c.line(f.a, yy - 6, f.b, yy - 3, .9); c.line(f.a, yy, f.b, yy - 3, .9); break; case 7: c.g(0xE566, f.a, yy, .7); c.wave(f.a + 2.2 * sp, qMax(f.b, f.a + 4 * sp), yy - 3, .4); break; } } };
            if (tab) { double lh = lanes.rows.size() * laneH; if (!std_) { shift(up, cy); } cy += lh + (lh ? .6 * sp : 0) + bendH + (std_ ? 1.6 : 1.2) * sp; drawLanes(cy - bendH - 1 * sp); pos.tabY = cy; for (int q = 0; q < pos.strings; ++q) items.prepend([&] { Item z{Item::Line}; z.ink = Ink::Line; z.x = left; z.x2 = xr; z.y = z.y2 = cy + q * TabGap * sp; z.size = .9; return z; }()); shift(tabI, cy); cy += (pos.strings - 1) * TabGap * sp + (std_ ? sp : 4.5 * sp); if (!std_ && !dyn.isEmpty()) { cy += 1.4 * sp; for (auto &d : dyn) c.g(d.cp, d.x - .8 * sp, cy, .9); } } else if (!lanes.rows.isEmpty()) { cy += lanes.rows.size() * laneH + .4 * sp; drawLanes(cy); }
            double a = pos.stdY >= 0 ? pos.stdY : pos.tabY, z = pos.tabY >= 0 ? pos.tabY + (pos.strings - 1) * TabGap * sp : pos.stdY + 4 * sp; c.line(left, a, left, z, 1.1); if (pos.stdY >= 0 && pos.tabY >= 0) { c.line(left - 5, a - 1, left - 5, z + 1, 3); } if (o.tracks.size() > 1 && si == 0) c.text(t.shortName.isEmpty() ? t.name.left(6) : t.shortName, left - 11, (a + z) / 2 + 3, 8.5, 1);
            pos.bottom = cy; cy += (tab ? 2.4 : 2.8) * sp; sys.staves << pos; firstStaff = false; Q_UNUSED(stave0);
        }
        if (sys.staves.size() > 1) { c.out = &items; auto &a = sys.staves.first(), &z = sys.staves.last(); c.line(left, a.stdY >= 0 ? a.stdY : a.tabY, left, z.tabY >= 0 ? z.tabY + (z.strings - 1) * TabGap * sp : z.stdY + 4 * sp, 1.1); }
        double h = cy; if (o.paged && y + h > pageTop + o.height - o.margin * .7 && y > pageTop + o.margin + 1 && !L.systems.isEmpty()) { pageTop = L.pages.last().bottom() + 24; L.pages << QRectF(0, pageTop, o.width, o.height); y = pageTop + o.margin; }
        // Un sistema más alto que la hoja (muchas pistas) alarga su página en vez de cortarse.
        if (o.paged && y + h + o.margin * .7 > L.pages.last().bottom()) L.pages.last().setBottom(y + h + o.margin * .7);
        for (auto &i : items) { i.y += y; if (i.kind == Item::Line) i.y2 += y; if (i.kind == Item::Path) i.path.translate(0, y); }
        for (auto &p : sys.staves) { p.top += y; p.bottom += y; if (p.stdY >= 0) p.stdY += y; if (p.tabY >= 0) p.tabY += y; }
        sys.items = items; sys.rect = QRectF(left - 30, y, xr - left + 34, h); L.systems << sys; y += h + 1.6 * sp; first = last + 1; if (o.horizontal) L.size.setWidth(xr + o.margin);
    }
    for (int i = 0; i < L.beats.size(); ++i) L.index[Layout::key(L.beats[i].ref)] = i;
    if (o.paged) { L.size = QSizeF(o.width, L.pages.last().bottom()); c.out = &L.header; for (int i = 0; i < L.pages.size(); ++i) { double by = L.pages[i].bottom() - 22; c.text(QString("%1 / %2").arg(i + 1).arg(L.pages.size()), cx, by, 9, 0, false, false, Ink::Faint); if (i == 0 && !s.copyright.isEmpty()) c.text(s.copyright, cx, by - 14, 9, 0, false, false, Ink::Faint); } }
    else { if (!o.horizontal) L.size.setWidth(o.width); L.size.setHeight(y + o.margin * .5); L.pages << QRectF(QPointF(), L.size); }
    return L;
}

double pitchY(const Track &t, const Bar &b, int midi, int key) { return 4 - (theory::spell(midi - t.transpose - ottShift(b.ottavia), key).step - clefBottom(b.clef)) * .5; }
int pitchAt(const Track &t, const Bar &b, double y, int key) {
    int best = 60; double bd = 1e9;
    for (int m = 12; m < 120; ++m) { auto s = theory::spell(m - t.transpose - ottShift(b.ottavia), key); if (s.alt != theory::keyAlt(s.step % 7, key)) continue; double d = std::abs(pitchY(t, b, m, key) - y); if (d < bd) { bd = d; best = m; } }
    return best;
}
