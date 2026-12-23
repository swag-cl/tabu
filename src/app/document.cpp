#include "document.h"
#include <QFileInfo>
#include <algorithm>
#include <cmath>

static bool before(const BeatRef &a, const BeatRef &b) { return a.bar != b.bar ? a.bar < b.bar : a.beat < b.beat; }
static double total(const Voice &v) { double t = 0; for (auto &b : v.beats) t += b.ticks(); return t; }
static Beat wholeRest() { Beat b; b.dur = 1; b.dyn = 5; return b; }
static bool placeholder(const Voice &v) { return v.beats.isEmpty() || (v.beats.size() == 1 && v.beats[0].rest() && v.beats[0].dur == 1); }

QList<Beat> restsFor(double t) {
    QList<Beat> r;
    while (t > 14) for (int d = 1; d <= 64; d *= 2) if (PPQ * 4 / d <= t + 1 || d == 64) { Beat b; b.dur = d; b.dyn = 5; r << b; t -= PPQ * 4 / d; break; }
    return r;
}
bool placeNote(const Track &t, const Staff &st, const Beat &b, Note &n, int midi) {
    if (!st.stringed()) { n.midi = qBound(0, midi, 127); return true; }
    int best = -1; double cost = 1e9;
    for (int s = 0; s < st.tuning.size(); ++s) {
        const int f = midi - st.tuning[s] - st.capo; const Note *o = b.noteOn(s);
        if (f < 0 || f > 24 || (o && o != &n && s != n.string)) continue;
        const double c = std::abs(s - n.string) * 4 + std::abs(f - n.fret) * .5 + (f > 15 ? 6 : 0);
        if (c < cost) { cost = c; best = s; }
    }
    if (best < 0) return false;
    Q_UNUSED(t); n.fret = midi - st.tuning[best] - st.capo; n.string = best; return true;
}

// Los destinos de ligaduras y hammer/pull se deducen de la nota anterior en la misma cuerda.
static void relink(Staff &st, int a, int b) {
    a = qMax(0, a - 1); b = qMin(b + 1, int(st.bars.size()) - 1);
    auto same = [](const Note &x, const Note &y) { return x.string >= 0 ? x.string == y.string : y.string < 0 && x.midi == y.midi && x.artic == y.artic; };
    for (int v = 0; v < 4; ++v) {
        Beat *prev = nullptr;
        for (int i = a; i <= b; ++i) {
            if (v >= st.bars[i].voices.size()) continue;
            for (auto &be : st.bars[i].voices[v].beats) {
                if (prev) for (auto &p : prev->notes) p.tieOrigin = std::any_of(be.notes.begin(), be.notes.end(), [&](auto &n) { return n.tieDest && same(n, p); });
                if (prev) for (auto &n : be.notes) {
                    auto p = std::find_if(prev->notes.begin(), prev->notes.end(), [&](auto &x) { return same(x, n); });
                    const bool found = p != prev->notes.end();
                    n.hopoDest = found && p->hopoOrigin; if (n.tieDest && !found) n.tieDest = false;
                }
                prev = &be;
            }
        }
    }
}

Document::Document(Score s, QString p, QObject *parent) : QObject(parent), path(std::move(p)), m_s(std::move(s)) {
    for (auto &t : m_s.tracks) for (auto &st : t.staves) for (auto &b : st.bars) { while (b.voices.size() < 4) b.voices << Voice{}; if (b.voices[0].beats.isEmpty()) b.voices[0].beats << wholeRest(); }
    string = qMax(0, int(staff().tuning.size()) - 1); m_clock.start();
}
QString Document::title() const { return !path.isEmpty() ? QFileInfo(path).fileName() : m_s.title.isEmpty() ? tr("Sin título") : m_s.title; }
const Beat *Document::beat(const BeatRef &r) const {
    if (r.track >= m_s.tracks.size() || r.staff >= m_s.tracks[r.track].staves.size()) return nullptr;
    auto &bars = m_s.tracks[r.track].staves[r.staff].bars; if (r.bar >= bars.size() || r.voice >= bars[r.bar].voices.size()) return nullptr;
    auto &bs = bars[r.bar].voices[r.voice].beats; return r.beat < bs.size() ? &bs[r.beat] : nullptr;
}
const Note *Document::note() const {
    auto b = beat(); if (!b) return nullptr;
    for (auto &n : b->notes) if (track().perc ? n.artic == artic : staff().stringed() ? n.string == string : n.midi == pitch) return &n;
    return nullptr;
}
void Document::clamp() {
    cur.track = qBound(0, cur.track, int(m_s.tracks.size()) - 1); cur.staff = qBound(0, cur.staff, int(track().staves.size()) - 1);
    cur.bar = qBound(0, cur.bar, int(m_s.bars.size()) - 1); cur.voice = qBound(0, cur.voice, 3);
    cur.beat = qBound(0, cur.beat, qMax(0, int(bar().voices[cur.voice].beats.size()) - 1));
    if (staff().stringed()) string = qBound(0, string, int(staff().tuning.size()) - 1);
    if (track().perc) artic = qBound(0, artic, qMax(0, int(track().artics.size()) - 1));
    if (selecting && !beat(anchor)) selecting = false;
}

// ---------- Cursor ----------
void Document::setCursor(BeatRef r, bool extend) {
    if (extend && !selecting) { anchor = cur; selecting = true; } else if (!extend) selecting = false;
    if (extend && (r.track != anchor.track || r.staff != anchor.staff)) return;
    if (extend) r.voice = anchor.voice;
    cur = r; clamp(); if (auto b = beat(); b && !b->rest()) m_dur = b->dur; emit cursorMoved();
}
void Document::setLine(int s, int p, int a) { string = s; pitch = qBound(0, p, 127); artic = a; clamp(); emit cursorMoved(); }
void Document::clearSelection() { if (selecting) { selecting = false; emit cursorMoved(); } }
void Document::selectBars(int a, int b) {
    if (a > b) std::swap(a, b);
    anchor = cur; anchor.bar = a; anchor.beat = 0; cur.bar = b; cur.beat = 1 << 20; selecting = true; clamp(); emit cursorMoved();
}
double Document::beatTick(const BeatRef &r) const { double t = 0; auto &bs = m_s.tracks[r.track].staves[r.staff].bars[r.bar].voices[r.voice].beats; for (int i = 0; i < r.beat && i < bs.size(); ++i) t += bs[i].ticks(); return t; }
void Document::moveBeat(int d, bool extend) {
    BeatRef r = cur; auto &v = bar().voices[cur.voice];
    if (d > 0) {
        if (r.beat + 1 < v.beats.size()) ++r.beat;
        else if (const double left = master().ticks() - total(v); !extend && left > 14 && !placeholder(v) && !master().freeTime && !(m_s.anacrusis && !cur.bar && v.beats.last().rest())) {
            edit(tr("Agregar tiempo"), [&](Score &s) { Beat n = v.beats.last(), b; b.dur = n.dur; b.dots = n.dots; b.tn = n.tn; b.td = n.td; b.sn = n.sn; b.sd = n.sd; b.dyn = n.dyn; if (b.ticks() > left + 1) { int dy = b.dyn; b = restsFor(left).value(0); b.dyn = dy; } s.tracks[cur.track].staves[cur.staff].bars[cur.bar].voices[cur.voice].beats << b; });
            ++r.beat;
        } else if (r.bar + 1 < m_s.bars.size()) { ++r.bar; r.beat = 0; }
        else if (!extend && !v.beats.isEmpty() && !placeholder(v)) { insertBars(m_s.bars.size(), 1); ++r.bar; r.beat = 0; }
    } else if (r.beat > 0) --r.beat;
    else if (r.bar > 0) { --r.bar; r.beat = 1 << 20; }
    setCursor(r, extend);
}
void Document::moveBar(int d, bool extend) { BeatRef r = cur; if (d < 0 && r.beat > 0 && !extend) r.beat = 0; else { r.bar = qBound(0, r.bar + d, int(m_s.bars.size()) - 1); r.beat = extend && d > 0 ? 1 << 20 : 0; } setCursor(r, extend); }
void Document::moveLine(int d) {
    if (track().perc) { // recorre las piezas por altura en el pentagrama
        QList<int> o; for (int i = 0; i < track().artics.size(); ++i) o << i;
        std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return track().artics[a].line > track().artics[b].line; });
        if (!o.isEmpty()) artic = o[qBound(0, int(o.indexOf(artic)) + d, int(o.size()) - 1)];
    } else if (staff().stringed()) { const int n = staff().tuning.size(); string = (string + d + n) % n; }
    else do pitch = qBound(12, pitch + d, 115); while (pitch > 12 && pitch < 115 && [&] { auto s = theory::spell(pitch - track().transpose, master().key); return s.alt != theory::keyAlt(s.step % 7, master().key); }());
    emit cursorMoved();
}
void Document::moveTrack(int d) { BeatRef r = cur; r.track = qBound(0, r.track + d, int(m_s.tracks.size()) - 1); r.staff = 0; r.beat = 0; setCursor(r); }
QList<BeatRef> Document::targets() const {
    if (!selecting) return beat() ? QList<BeatRef>{cur} : QList<BeatRef>{};
    BeatRef a = anchor, b = cur; if (before(b, a)) std::swap(a, b); QList<BeatRef> r;
    for (int i = a.bar; i <= b.bar; ++i) { const int n = staff().bars[i].voices[cur.voice].beats.size(); for (int k = i == a.bar ? a.beat : 0; k < n && (i < b.bar || k <= b.beat); ++k) { BeatRef x = cur; x.bar = i; x.beat = k; r << x; } }
    return r;
}
QPair<int, int> Document::barRange() const { return selecting ? qMakePair(qMin(anchor.bar, cur.bar), qMax(anchor.bar, cur.bar)) : qMakePair(cur.bar, cur.bar); }

// ---------- Historial ----------
void Document::edit(const QString &label, const std::function<void(Score &)> &fn, const QString &key) {
    const bool merge = !key.isEmpty() && key == m_key && m_clock.elapsed() < 1200 && canUndo();
    if (!merge) { m_undo << State{label, m_s, cur, string, m_rev}; if (m_undo.size() > 400) m_undo.removeFirst(); }
    m_redo.clear(); fn(m_s); m_rev = ++m_next; m_key = key; m_clock.restart(); clamp();
    auto r = barRange(); relink(m_s.tracks[cur.track].staves[cur.staff], r.first, r.second);
    emit changed();
}
void Document::undo() { if (!canUndo()) return; State st = m_undo.takeLast(); m_redo << State{st.label, m_s, cur, string, m_rev}; m_s = st.s; cur = st.cur; string = st.string; m_rev = st.rev; m_key.clear(); clamp(); emit changed(); emit cursorMoved(); }
void Document::redo() { if (!canRedo()) return; State st = m_redo.takeLast(); m_undo << State{st.label, m_s, cur, string, m_rev}; m_s = st.s; cur = st.cur; string = st.string; m_rev = st.rev; m_key.clear(); clamp(); emit changed(); emit cursorMoved(); }

// ---------- Notas ----------
static Beat *at(Score &s, const BeatRef &r) { return &s.tracks[r.track].staves[r.staff].bars[r.bar].voices[r.voice].beats[r.beat]; }
bool Document::allBeats(const BeatGet &g) const { auto t = targets(); return !t.isEmpty() && std::all_of(t.begin(), t.end(), [&](auto &r) { return g(*beat(r)); }); }
bool Document::allNotes(const NoteGet &g) const {
    if (!selecting) if (auto n = note()) return g(*n);
    int c = 0; for (auto &r : targets()) for (auto &n : beat(r)->notes) { ++c; if (!g(n)) return false; } return c;
}
void Document::editNotes(const QString &label, const std::function<void(Note &)> &fn, const QString &key) {
    const auto t = targets(); if (std::none_of(t.begin(), t.end(), [&](auto &r) { return !beat(r)->rest(); })) return;
    const int one = !selecting && note() ? int(note() - beat()->notes.constData()) : -1;
    edit(label, [&](Score &s) { for (auto &r : t) { auto &ns = at(s, r)->notes; for (int i = 0; i < ns.size(); ++i) if (one < 0 || i == one) fn(ns[i]); } }, key);
}
void Document::editBeats(const QString &label, const std::function<void(Beat &)> &fn, const QString &key) { const auto t = targets(); if (!t.isEmpty()) edit(label, [&](Score &s) { for (auto &r : t) fn(*at(s, r)); }, key); }
void Document::toggleNotes(const QString &l, const NoteGet &g, const NoteSet &f) { const bool on = !allNotes(g); editNotes(l, [&](Note &n) { f(n, on); }); }
void Document::toggleBeats(const QString &l, const BeatGet &g, const BeatSet &f) { const bool on = !allBeats(g); editBeats(l, [&](Beat &b) { f(b, on); }); }
Beat &Document::input(Score &s) {
    auto &v = s.tracks[cur.track].staves[cur.staff].bars[cur.bar].voices[cur.voice];
    if (placeholder(v)) { Beat b; b.dur = m_dur; b.dyn = 5; for (int i = cur.bar - 1; i >= 0 && i > cur.bar - 8; --i) if (auto &p = s.tracks[cur.track].staves[cur.staff].bars[i].voices[cur.voice].beats; !p.isEmpty() && !p.last().rest()) { b.dyn = p.last().dyn; break; } v.beats = {b}; cur.beat = 0; }
    return v.beats[qMin(cur.beat, int(v.beats.size()) - 1)];
}
void Document::audition() { if (auto n = note()) emit auditioned(cur.track, theory::sounding(track(), staff(), *n)); }
void Document::typeDigit(int d) {
    selecting = false;
    if (track().perc) { // dos cifras: número MIDI de la pieza (36 bombo, 38 caja, 42 hi-hat…)
        if (m_digit < 0 || m_clock.elapsed() > 1500) { m_digit = d; m_clock.restart(); return; }
        const int midi = m_digit * 10 + d; m_digit = -1; if (midi < 27 || midi > 87) return;
        edit(tr("Escribir percusión"), [&](Score &s) { artic = articulationFor(s.tracks[cur.track], midi); Beat &b = input(s); for (auto &n : b.notes) if (n.artic == artic) return; Note n; n.artic = artic; b.notes << n; }); audition(); emit cursorMoved(); return;
    }
    if (!staff().stringed()) return;
    const QString key = QString("traste %1 %2 %3 %4 %5").arg(cur.track).arg(cur.bar).arg(cur.voice).arg(cur.beat).arg(string);
    int fret = d; if (auto n = note(); n && key == m_key && m_clock.elapsed() < 1200 && n->fret * 10 + d <= 36) fret = n->fret * 10 + d;
    edit(tr("Escribir nota"), [&](Score &s) { Beat &b = input(s); int i = b.noteIndex(string); if (i < 0) { Note n; n.string = string; b.notes << n; i = b.notes.size() - 1; } auto &n = b.notes[i]; n.fret = fret; n.dead = n.tieDest = false; n.hasSpell = false; }, key);
    audition(); emit cursorMoved();
}
void Document::toggleAt(int st, int fret, int midi, int ar) {
    selecting = false; const bool perc = track().perc, str = staff().stringed(); if (perc) artic = ar; else if (str) string = st; else pitch = midi;
    const Note *o = note(); const bool remove = o && (!str || o->fret == fret);
    edit(remove ? tr("Quitar nota") : tr("Escribir nota"), [&](Score &s) {
        Beat &b = input(s); int i = -1; for (int k = 0; k < b.notes.size(); ++k) if (perc ? b.notes[k].artic == ar : str ? b.notes[k].string == st : b.notes[k].midi == midi) i = k;
        if (remove) { if (i >= 0) b.notes.removeAt(i); return; }
        if (i < 0) { Note n; if (str) n.string = st; else if (!perc) n.midi = midi; n.artic = perc ? ar : 0; b.notes << n; i = b.notes.size() - 1; }
        if (str) b.notes[i].fret = fret; b.notes[i].dead = false; b.notes[i].hasSpell = false; });
    if (!remove) audition(); emit cursorMoved();
}
void Document::toggleLine() { if (track().perc) toggleAt(-1, 0, -1, artic); else if (!staff().stringed()) toggleAt(-1, 0, pitch, 0); }
void Document::setDuration(int d) { m_dur = d; editBeats(tr("Cambiar duración"), [d](Beat &b) { b.dur = d; }); if (targets().isEmpty()) emit cursorMoved(); }
void Document::stepDuration(int d) { editBeats(tr("Cambiar duración"), [&](Beat &b) { b.dur = d > 0 ? qMax(1, b.dur / 2) : qMin(64, b.dur * 2); m_dur = b.dur; }); }
void Document::tie(bool whole) {
    BeatRef p = cur; if (p.beat > 0) --p.beat; else if (p.bar > 0) { --p.bar; p.beat = int(staff().bars[p.bar].voices[p.voice].beats.size()) - 1; } else return;
    const Beat *pb = p.beat >= 0 ? beat(p) : nullptr; if (!pb || pb->rest()) return;
    if (auto n = note(); n && n->tieDest && !whole) { editNotes(tr("Quitar ligadura"), [](Note &x) { x.tieDest = false; }); return; }
    const Beat prev = *pb; edit(tr("Ligar"), [&](Score &s) { Beat &b = input(s); for (auto &o : prev.notes) { if (!whole && prev.notes.size() > 1 && (staff().stringed() ? o.string != string : o.midi != pitch)) continue; Note n; n.string = o.string; n.fret = o.fret; n.midi = o.midi; n.artic = o.artic; n.tieDest = true; n.letRing = o.letRing; n.palmMute = o.palmMute; int i = -1; for (int k = 0; k < b.notes.size(); ++k) if (o.string >= 0 ? b.notes[k].string == o.string : b.notes[k].midi == o.midi) i = k; if (i >= 0) b.notes[i] = n; else b.notes << n; } });
}
void Document::grace(int kind) {
    auto b = beat(); if (!b) return; if (b->grace) { editBeats(tr("Quitar apoyatura"), [](Beat &x) { x.grace = 0; }); return; }
    edit(tr("Agregar apoyatura"), [&](Score &s) { Beat g; g.dur = 32; g.grace = kind; g.dyn = b->dyn; if (auto n = note()) { Note x; x.string = n->string; x.fret = n->fret; x.midi = n->midi; x.artic = n->artic; g.notes << x; } auto &v = s.tracks[cur.track].staves[cur.staff].bars[cur.bar].voices[cur.voice].beats; v.insert(cur.beat, g); });
}
void Document::erase() {
    if (selecting) { editBeats(tr("Borrar"), [](Beat &b) { b.notes.clear(); b.chord.clear(); b.text.clear(); }); return; }
    auto b = beat(); if (!b) return; if (b->rest()) { deleteBeats(); return; }
    if (!note()) return; const int i = note() - b->notes.constData(); edit(tr("Borrar nota"), [&](Score &s) { at(s, cur)->notes.removeAt(i); });
}
void Document::makeRest() { edit(tr("Silencio"), [&](Score &s) { if (targets().isEmpty() || !beat()) input(s); for (auto &r : targets()) { Beat &b = *at(s, r); b.notes.clear(); } }); }
void Document::insertBeat() { auto b = beat(); if (!b) return; edit(tr("Insertar tiempo"), [&](Score &s) { Beat n; n.dur = b->dur; n.dots = b->dots; n.tn = b->tn; n.td = b->td; n.dyn = b->dyn; s.tracks[cur.track].staves[cur.staff].bars[cur.bar].voices[cur.voice].beats.insert(cur.beat, n); }); }
void Document::deleteBeats() {
    auto t = targets(); if (t.isEmpty()) return; selecting = false;
    edit(tr("Borrar tiempo"), [&](Score &s) { for (int i = t.size() - 1; i >= 0; --i) { auto &v = s.tracks[t[i].track].staves[t[i].staff].bars[t[i].bar].voices[t[i].voice].beats; v.removeAt(t[i].beat); if (v.isEmpty() && t[i].voice == 0) v << wholeRest(); } cur = t.first(); });
    emit cursorMoved();
}
void Document::shift(int d) { const bool str = staff().stringed(); if (track().perc) return; const bool single = !selecting && note(); const int p = pitch + d; editNotes(tr("Subir o bajar"), [&](Note &n) { if (n.string >= 0 && str) n.fret = qBound(0, n.fret + d, 36); else n.midi = qBound(0, n.midi + d, 127); n.hasSpell = false; }); if (single && !str) pitch = p; if (single) audition(); emit cursorMoved(); }
void Document::changeString(int d) {
    if (!staff().stringed() || !note()) return; const int to = string + d; if (to < 0 || to >= staff().tuning.size() || beat()->noteOn(to)) return;
    const int f = staff().tuning[string] + note()->fret - staff().tuning[to]; if (f < 0 || f > 36) return; editNotes(tr("Mover a otra cuerda"), [&](Note &n) { n.string = to; n.fret = f; }); string = to; emit cursorMoved();
}
void Document::transpose(int d, int scope) {
    const auto sel = targets();
    edit(tr("Transponer"), [&](Score &s) {
        auto one = [&](const Track &t, const Staff &st, Beat &b) { for (auto &n : b.notes) { Note m = n; m.hasSpell = false; if (placeNote(t, st, b, m, (n.string >= 0 && st.stringed() ? st.tuning.value(n.string) + st.capo + n.fret : n.midi) + d)) n = m; } };
        if (scope == 0) { const Track tr = s.tracks[cur.track]; if (!tr.perc) for (auto &r : sel) one(tr, tr.staves[cur.staff], *at(s, r)); return; }
        for (int i = 0; i < s.tracks.size(); ++i) { if (s.tracks[i].perc || (scope == 1 && i != cur.track)) continue; const Track tr = s.tracks[i]; for (int k = 0; k < tr.staves.size(); ++k) for (auto &b : s.tracks[i].staves[k].bars) for (auto &v : b.voices) for (auto &be : v.beats) one(tr, tr.staves[k], be); } });
}
void Document::moveToVoice(int v) {
    if (v == cur.voice) return; const auto r = barRange();
    edit(tr("Mover a la voz %1").arg(v + 1), [&](Score &s) { for (int i = r.first; i <= r.second; ++i) { auto &vs = s.tracks[cur.track].staves[cur.staff].bars[i].voices; std::swap(vs[v], vs[cur.voice]); if (vs[0].beats.isEmpty()) vs[0].beats << wholeRest(); } });
    selecting = false; cur.voice = v; cur.beat = 0; clamp(); emit cursorMoved();
}
void Document::completeBars() {
    const auto r = barRange(); const bool all = !selecting;
    edit(tr("Completar compases con silencios"), [&](Score &s) { auto &bars = s.tracks[cur.track].staves[cur.staff].bars; for (int i = all ? 0 : r.first; i <= (all ? bars.size() - 1 : r.second); ++i) for (auto &v : bars[i].voices) if (!placeholder(v)) if (const double left = s.barTicks(i) - total(v); left > 14) v.beats << restsFor(left); });
}

// ---------- Compases y pistas ----------
void Document::insertBars(int pos, int n) {
    edit(tr("Insertar compás"), [&](Score &s) {
        const MasterBar ref = s.bars[qBound(0, pos ? pos - 1 : 0, int(s.bars.size()) - 1)]; MasterBar m; m.num = ref.num; m.den = ref.den; m.key = ref.key; m.minor = ref.minor; m.triplet = ref.triplet;
        for (int i = 0; i < n; ++i) s.bars.insert(pos, m);
        for (auto &t : s.tracks) { for (auto &st : t.staves) { Bar b; b.clef = st.bars[qBound(0, pos ? pos - 1 : 0, int(st.bars.size()) - 1)].clef; b.voices[0].beats << wholeRest(); for (int i = 0; i < n; ++i) st.bars.insert(pos, b); } for (auto &c : t.soundChanges) if (c.bar >= pos && c.bar) c.bar += n; for (auto &c : t.mixChanges) if (c.bar >= pos && c.bar) c.bar += n; }
        for (auto &t : s.tempos) if (t.bar >= pos && t.bar) t.bar += n; for (auto &q : s.audio.sync) if (q.bar >= pos && q.bar) q.bar += n; });
}
void Document::deleteBars() {
    auto [a, b] = barRange(); const int n = b - a + 1; if (n >= m_s.bars.size()) return; const int from = a, to = b; selecting = false;
    edit(tr("Eliminar compás"), [&](Score &s) {
        s.bars.remove(from, n);
        for (auto &t : s.tracks) { for (auto &st : t.staves) st.bars.remove(from, n); QList<SoundChange> k; SoundChange last; bool had = false; for (auto &c : t.soundChanges) if (c.bar < from) k << c; else if (c.bar > to) { auto x = c; x.bar -= n; k << x; } else { last = c; had = true; } if (had && from < s.bars.size()) { last.bar = from; last.pos = 0; if (std::none_of(k.begin(), k.end(), [&](auto &x) { return x.bar == from && x.pos <= 0; })) k << last; } t.soundChanges = k;
            QList<MixChange> m; for (bool pan : {false, true}) { const MixChange *z = nullptr; for (auto &c : t.mixChanges) if (c.pan == pan) { if (c.bar < from) m << c; else if (c.bar > to) { auto x = c; x.bar -= n; m << x; } else z = &c; } if (z && from < s.bars.size() && std::none_of(m.begin(), m.end(), [&](auto &x) { return x.pan == pan && x.bar == from && x.pos <= 0; })) { auto x = *z; x.bar = from; x.pos = 0; m << x; } } t.mixChanges = m; t.normalize(); }
        QList<Tempo> k; Tempo last; bool had = false; for (auto &c : s.tempos) if (c.bar < from) k << c; else if (c.bar > to) { auto x = c; x.bar -= n; k << x; } else { last = c; had = true; }
        if (had && from < s.bars.size()) { last.bar = from; last.pos = 0; if (std::none_of(k.begin(), k.end(), [&](auto &x) { return x.bar == from && x.pos <= 0; })) k << last; std::stable_sort(k.begin(), k.end(), [](auto &x, auto &y) { return x.bar != y.bar ? x.bar < y.bar : x.pos < y.pos; }); }
        s.audio.sync.removeIf([&](auto &q) { return q.bar >= from && q.bar <= to && q.bar; }); for (auto &q : s.audio.sync) if (q.bar > to) q.bar -= n;
        s.tempos = k; cur.bar = qMin(from, int(s.bars.size()) - 1); cur.beat = 0; });
    emit cursorMoved();
}
void Document::editBars(const QString &l, const std::function<void(MasterBar &)> &fn) { auto [a, b] = barRange(); const int x = a, y = b; edit(l, [&](Score &s) { for (int i = x; i <= y; ++i) fn(s.bars[i]); }); }
void Document::addTrack(const QString &kind) { edit(tr("Agregar pista"), [&](Score &s) { s.tracks.insert(cur.track + 1, makeTrack(kind, s.bars.size(), s)); for (auto &st : s.tracks[cur.track + 1].staves) for (auto &b : st.bars) { while (b.voices.size() < 4) b.voices << Voice{}; if (b.voices[0].beats.isEmpty()) b.voices[0].beats << wholeRest(); } }); moveTrack(1); string = qMax(0, int(staff().tuning.size()) - 1); emit cursorMoved(); }
void Document::deleteTrack() { if (m_s.tracks.size() < 2) return; selecting = false; edit(tr("Eliminar pista"), [&](Score &s) { s.tracks.removeAt(cur.track); }); emit cursorMoved(); }
void Document::duplicateTrack() { edit(tr("Duplicar pista"), [&](Score &s) { s.tracks.insert(cur.track + 1, Track(s.tracks[cur.track])); }); moveTrack(1); }
void Document::shiftTrack(int d) { const int to = cur.track + d; if (to < 0 || to >= m_s.tracks.size()) return; edit(tr("Mover pista"), [&](Score &s) { s.tracks.move(cur.track, to); cur.track = to; }); emit cursorMoved(); }
void Document::setTempo(int b, double bpm, int unit, const QString &text, bool linear) {
    edit(tr("Cambiar tempo"), [&](Score &s) { Tempo t; t.bar = b; t.bpm = bpm; t.unit = unit; t.text = text; t.linear = linear; for (auto &x : s.tempos) if (x.bar == b && x.pos <= 0) { x = t; return; } int i = 0; while (i < s.tempos.size() && s.tempos[i].bar < b) ++i; s.tempos.insert(i, t); });
}

// ---------- Portapapeles: grupos de tiempos por compás ----------
struct Clip { QList<QList<Beat>> bars; bool stringed = true, perc = false; };
static Clip gClip;
bool Document::canPaste() { return !gClip.bars.isEmpty(); }
void Document::copy() {
    const auto t = targets(); if (t.isEmpty()) return; gClip = {}; gClip.stringed = staff().stringed(); gClip.perc = track().perc; int last = -1;
    for (auto &r : t) { if (r.bar != last) { gClip.bars << QList<Beat>{}; last = r.bar; } gClip.bars.last() << *beat(r); }
}
void Document::cut() { copy(); if (selecting) erase(); else makeRest(); }
void Document::paste() {
    if (!canPaste() || gClip.perc != track().perc) return; selecting = false; const int need = cur.bar + gClip.bars.size() - int(m_s.bars.size());
    if (need > 0) insertBars(m_s.bars.size(), need);
    edit(tr("Pegar"), [&](Score &s) { Track &t = s.tracks[cur.track]; Staff &st = t.staves[cur.staff];
        for (int g = 0; g < gClip.bars.size(); ++g) {
            QList<Beat> in = gClip.bars[g]; auto &v = st.bars[cur.bar + g].voices[cur.voice].beats; if (placeholder({v})) v.clear(); int i = g ? 0 : qMin(cur.beat, int(v.size()));
            for (auto &b : in) b.notes.removeIf([&](const Note &n) { return st.stringed() ? n.string < 0 || n.string >= st.tuning.size() : n.string >= 0; });
            double len = 0, gone = 0; for (auto &b : in) len += b.ticks(); while (i < v.size() && gone < len - 1) { gone += v[i].ticks(); v.removeAt(i); }
            int k = i; for (auto &b : in) v.insert(k++, b); if (gone > len + 14) for (auto &b : restsFor(gone - len)) v.insert(k++, b); } });
    emit cursorMoved();
}
