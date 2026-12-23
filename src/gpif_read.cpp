// Lector de GPIF (score.gpif): GP6, GP7 y GP8.
#include "formats.h"
#include <QDomDocument>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

static QString rawXml(const QDomNode &n) { QString s; QTextStream t(&s); n.save(t, -1); return s; }
static QString txt(const QDomElement &e, const char *tag) { return e.firstChildElement(tag).text(); }
static QList<int> ints(const QString &s) { QList<int> r; for (auto &x : s.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) r << x.toInt(); return r; }
template <class F> static void each(const QDomElement &p, F f) { for (auto e = p.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) f(e, e.tagName()); }
template <class F> static void eachProp(const QDomElement &p, F f) { for (auto e = p.firstChildElement("Property"); !e.isNull(); e = e.nextSiblingElement("Property")) f(e, e.attribute("name")); }
static double num(const QDomElement &e) { return e.firstChildElement().text().toDouble(); }

static bool bendProp(Curve &c, const QString &n, double v, const QString &pre) {
    if (!n.startsWith(pre)) return false;
    QString k = n.mid(pre.size());
    if (k == "OriginValue") c.origin = v; else if (k == "OriginOffset") c.oOff = v;
    else if (k == "MiddleValue") c.middle = v; else if (k == "MiddleOffset1") c.mOff1 = v; else if (k == "MiddleOffset2") c.mOff2 = v;
    else if (k == "DestinationValue") c.dest = v; else if (k == "DestinationOffset") c.dOff = v; else return false;
    return true;
}
// Algunos archivos omiten el punto intermedio: se reparte en línea recta.
static void fixCurve(Curve &c, bool mid, bool o1, bool o2) {
    if (!c.on) return;
    if (!mid) { c.middle = (c.origin + c.dest) / 2; c.mOff1 = c.mOff2 = (c.oOff + c.dOff) / 2; }
    else { if (!o1 && !o2) c.mOff1 = c.mOff2 = 50; else if (!o1) c.mOff1 = c.mOff2; else if (!o2) c.mOff2 = c.mOff1; }
}

static Note readNote(const QDomElement &e, int &element, int &variation) {
    Note n; element = variation = -1; int tone = -1, oct = -1; bool mid = false, o1 = false, o2 = false;
    each(e, [&](const QDomElement &c, const QString &t) {
        if (t == "InstrumentArticulation") n.artic = c.text().toInt();
        else if (t == "Tie") { n.tieOrigin = c.attribute("origin") == "true"; n.tieDest = c.attribute("destination") == "true"; }
        else if (t == "AntiAccent") n.ghost = c.text().compare("normal", Qt::CaseInsensitive) == 0;
        else if (t == "LetRing") n.letRing = true;
        else if (t == "Accent") n.accent = c.text().toInt();
        else if (t == "Trill") n.trill = c.text().toInt();
        else if (t == "Vibrato") n.vibrato = c.text() == "Wide" ? 2 : 1;
        else if (t == "LeftFingering") n.leftFinger = c.text();
        else if (t == "RightFingering") n.rightFinger = c.text();
        else if (t == "Ornament") n.ornament = c.text();
        else if (t == "Properties") eachProp(c, [&](const QDomElement &p, const QString &k) {
            if (k == "String") n.string = p.firstChildElement().text().toInt();
            else if (k == "Fret") n.fret = p.firstChildElement().text().toInt();
            else if (k == "Midi") n.midi = p.firstChildElement().text().toInt();
            else if (k == "Tone") tone = p.firstChildElement().text().toInt();
            else if (k == "Octave") oct = p.firstChildElement().text().toInt();
            else if (k == "Element") element = p.firstChildElement().text().toInt();
            else if (k == "Variation") variation = p.firstChildElement().text().toInt();
            else if (k == "ConcertPitch") {}  // se recalcula al guardar
            else if (k == "TransposedPitch") { n.hasSpell = true; n.spell = p.firstChildElement("Pitch").firstChildElement("Accidental").text(); }
            else if (k == "Muted") n.dead = true;
            else if (k == "PalmMuted") n.palmMute = true;
            else if (k == "HopoOrigin") n.hopoOrigin = true;
            else if (k == "HopoDestination") n.hopoDest = true;
            else if (k == "LeftHandTapped") n.lhTap = true;
            else if (k == "Tapped") n.tapped = true;
            else if (k == "ShowStringNumber") n.showString = true;
            else if (k == "Slide") n.slide = p.firstChildElement().text().toInt();
            else if (k == "Bended") n.bend.on = true;
            else if (k == "Harmonic") {}
            else if (k == "HarmonicFret") n.hfret = num(p);
            else if (k == "HarmonicType") { static const QHash<QString, Harm> h{{"natural", Harm::Natural}, {"artificial", Harm::Artificial}, {"pinch", Harm::Pinch}, {"tap", Harm::Tap}, {"semi", Harm::Semi}, {"feedback", Harm::Feedback}};
                n.harm = h.value(p.firstChildElement().text().toLower(), Harm::None); }
            else if (bendProp(n.bend, k, num(p), "Bend")) { mid |= k == "BendMiddleValue"; o1 |= k == "BendMiddleOffset1"; o2 |= k == "BendMiddleOffset2"; }
            else n.extraProps << rawXml(p);
        });
        else n.extra << rawXml(c);
    });
    fixCurve(n.bend, mid, o1, o2);
    if (n.string < 0 && n.midi < 0 && tone >= 0) n.midi = oct * 12 + tone;  // GP6 guarda tono y octava
    return n;
}

static QList<Fx> readChain(const QDomElement &c) {
    QList<Fx> r; for (auto e = c.firstChildElement("Effect"); !e.isNull(); e = e.nextSiblingElement("Effect")) { Fx f; f.id = e.attribute("id"); each(e, [&](const QDomElement &x, const QString &t) { if (t == "ByPass") f.on = false; else if (t == "Parameters") for (auto &v : x.text().split(' ', Qt::SkipEmptyParts)) f.p << v.toDouble(); else f.extra += rawXml(x); }); r << f; }
    while (!r.isEmpty() && r.last().id.isEmpty()) r.removeLast(); return r;
}
QList<Fx> chainOf(const QString &soundXml) { QDomDocument d; d.setContent(soundXml); return readChain(d.documentElement().firstChildElement("RSE").firstChildElement("EffectChain")); }

static Beat readBeat(const QDomElement &e, const QHash<QString, QDomElement> &notes, const QHash<QString, Beat> &rh, QList<QPair<int, int>> &ev) {
    static const QStringList dyn{"PPP", "PP", "P", "MP", "MF", "F", "FF", "FFF"};
    Beat b = rh.value(e.firstChildElement("Rhythm").attribute("ref"));
    each(e, [&](const QDomElement &c, const QString &t) {
        const QString v = c.text();
        if (t == "Rhythm") {}
        else if (t == "Notes") for (auto &id : v.split(' ', Qt::SkipEmptyParts)) { auto it = notes.find(id); if (it == notes.end()) continue; int a, w; b.notes << readNote(*it, a, w); ev << qMakePair(a, w); }
        else if (t == "Dynamic") b.dyn = qMax(0, int(dyn.indexOf(v)));
        else if (t == "GraceNotes") b.grace = v == "OnBeat" ? 2 : 1;
        else if (t == "FreeText") b.text = v;
        else if (t == "Chord") b.chord = v;
        else if (t == "Arpeggio") b.arpeggio = v == "Up" ? 2 : 1;
        else if (t == "Tremolo") b.tremolo = v == "1/2" ? 8 : v == "1/4" ? 16 : 32;
        else if (t == "Fadding") b.fade = v == "FadeIn" ? 1 : v == "FadeOut" ? 2 : 3;
        else if (t == "Wah") b.wah = v == "Open" ? 1 : 2;
        else if (t == "Hairpin") b.hairpin = v == "Crescendo" ? 1 : 2;
        else if (t == "Ottavia") b.ottavia = v;
        else if (t == "DeadSlapped") b.deadSlap = true;
        else if (t == "Golpe") b.golpe = v == "Thumb" ? 2 : 1;
        else if (t == "Lyrics") each(c, [&](const QDomElement &l, const QString &) { b.lyrics << l.text(); });
        else if (t == "Whammy") { auto g = [&](const char *a) { return c.attribute(a).toDouble(); }; b.whammy = {true, g("originValue"), g("middleValue"), g("destinationValue"), g("originOffset"), g("middleOffset1"), g("middleOffset2"), g("destinationOffset")}; }
        else if (t == "Properties") { bool mid = false, o1 = false, o2 = false; eachProp(c, [&](const QDomElement &p, const QString &k) {
            if (k == "Brush") b.brush = p.firstChildElement().text() == "Up" ? 2 : 1;
            else if (k == "PickStroke") b.pick = p.firstChildElement().text() == "Up" ? 2 : 1;
            else if (k == "Slapped") b.slap = true; else if (k == "Popped") b.pop = true;
            else if (k == "VibratoWTremBar") b.barVibrato = p.firstChildElement().text() == "Wide" ? 2 : 1;
            else if (k == "BarreFret") b.barre = qBound(0, p.firstChildElement().text().toInt(), 36); else if (k == "BarreString") b.halfBarre = p.firstChildElement().text().toInt() > 0;
            else if (k == "Rasgueado") b.rasgueado = p.firstChildElement().text();
            else if (k == "WhammyBar") b.whammy.on = true;
            else if (bendProp(b.whammy, k, num(p), "WhammyBar")) { mid |= k.endsWith("MiddleValue"); o1 |= k.endsWith("MiddleOffset1"); o2 |= k.endsWith("MiddleOffset2"); }
            else b.extraProps << rawXml(p); }); if (mid || o1 || o2) fixCurve(b.whammy, mid, o1, o2); }
        else b.extra << rawXml(c);
    });
    return b;
}

static Chord readChord(const QDomElement &i) {
    Chord c; c.name = i.attribute("name"); auto d = i.firstChildElement("Diagram"); c.raw = rawXml(i);
    c.baseFret = d.attribute("baseFret").toInt(); c.frets = QList<int>(qBound(0, d.attribute("stringCount").toInt(), 12), -1);
    for (auto f = d.firstChildElement("Fret"); !f.isNull(); f = f.nextSiblingElement("Fret")) { int s = f.attribute("string").toInt(); if (s >= 0 && s < c.frets.size()) c.frets[s] = f.attribute("fret").toInt(); }
    return c;
}

static void readStaffProps(const QDomElement &props, Staff &s) {
    eachProp(props, [&](const QDomElement &p, const QString &k) {
        if (k == "Tuning") { s.tuning = ints(p.firstChildElement("Pitches").text()); s.tuningName = txt(p, "Label"); if (p.firstChildElement("Flat").isElement()) s.extraProps << QString(); }
        else if (k == "CapoFret") s.capo = p.firstChildElement().text().toInt();
        else if (k == "DiagramCollection" || k == "DiagramWorkingSet") {
            auto items = p.firstChildElement("Items");
            for (auto i = items.firstChildElement("Item"); !i.isNull(); i = i.nextSiblingElement("Item")) if (!s.chords.contains(i.attribute("id"))) s.chords[i.attribute("id")] = readChord(i);
        } else if (k != "ChordCollection" && k != "ChordWorkingSet") s.extraProps << rawXml(p);
    });
    s.extraProps.removeAll(QString());
}

static void readArtics(Track &t, const QDomElement &set, bool patch) {
    auto els = set.firstChildElement("Elements");
    for (auto el = els.firstChildElement("Element"); !el.isNull(); el = el.nextSiblingElement("Element"))
        for (auto a = el.firstChildElement("Articulations").firstChildElement("Articulation"); !a.isNull(); a = a.nextSiblingElement("Articulation")) {
            if (patch) {  // NotationPatch reposiciona elementos existentes por nombre
                for (auto &x : t.artics) if (x.name == txt(a, "Name")) { x.line = txt(a, "StaffLine").toInt(); if (!txt(a, "Noteheads").isEmpty()) x.heads = txt(a, "Noteheads").split(' '); }
                continue;
            }
            t.artics << Articulation{txt(a, "Name"), txt(el, "Name"), txt(el, "Type"), txt(a, "StaffLine").toInt(), txt(a, "Noteheads").split(' ', Qt::SkipEmptyParts), ints(txt(a, "InputMidiNumbers")), txt(a, "OutputMidiNumber").toInt()};
        }
}

static Track readTrack(const QDomElement &e) {
    Track t; t.staves.clear(); t.sounds.clear(); t.rse = t.stringed = false; t.transpose = 0; t.palmMute = 0; int prog = 25; bool gp7 = false; bool gp6Gm = false; Staff loose; QList<QPair<QDomElement, bool>> sets; QList<QPair<SoundChange, QString>> ch;
    each(e, [&](const QDomElement &c, const QString &k) {
        if (k == "Name") t.name = c.text(); else if (k == "ShortName") t.shortName = c.text();
        else if (k == "Color") { auto v = ints(c.text()); if (v.size() == 3) t.color = QColor(v[0], v[1], v[2]); }
        else if (k == "Instrument") { QString r = c.attribute("ref"); t.perc = r.startsWith("drm") || r.contains("perc"); gp6Gm = true; }
        else if (k == "InstrumentSet") { t.perc = txt(c, "Type") == "drumKit" || txt(c, "Type").contains("perc", Qt::CaseInsensitive); t.rawInstrumentSet = rawXml(c); sets.prepend({c, false}); }
        else if (k == "NotationPatch") { sets << qMakePair(c, true); t.extra << rawXml(c); }
        else if (k == "Transpose") t.transpose = txt(c, "Chromatic").toInt() + 12 * txt(c, "Octave").toInt();
        else if (k == "PlaybackState") { t.mute = c.text() == "Mute"; t.solo = c.text() == "Solo"; }
        else if (k == "GeneralMidi") { prog = txt(c, "Program").toInt(); if (c.attribute("table") == "Percussion") t.perc = true; t.extra << rawXml(c); }
        else if (k == "MidiConnection" || k == "MIDISettings") { if (txt(c, "PrimaryChannel") == "9") t.perc = true; t.extra << rawXml(c); }
        else if (k == "Staves") for (auto s = c.firstChildElement("Staff"); !s.isNull(); s = s.nextSiblingElement("Staff")) { Staff st; readStaffProps(s.firstChildElement("Properties"), st); t.staves << st; }
        else if (k == "Properties") readStaffProps(c, loose);
        else if (k == "Lyrics") { for (auto l = c.firstChildElement("Line"); !l.isNull(); l = l.nextSiblingElement("Line")) t.lyrics << txt(l, "Text"); t.extra << rawXml(c); }
        else if (k == "PlayingStyle") { t.style = c.text(); gp7 = true; } else if (k == "PalmMute") t.palmMute = c.text().toDouble(); else if (k == "AutoAccentuation") t.accentuation = c.text().toDouble(); else if (k == "AutoBrush") t.autoBrush = true;
        else if (k == "LetRingThroughout") t.autoLetRing = true; else if (k == "UseOneChannelPerString") t.stringed = true; else if (k == "AudioEngineState") t.rse = c.text() == "RSE";
        else if (k == "Sounds") for (auto s = c.firstChildElement("Sound"); !s.isNull(); s = s.nextSiblingElement("Sound")) t.sounds << Sound{txt(s, "Path"), txt(s, "Name"), txt(s, "Role"), rawXml(s), qBound(0, txt(s.firstChildElement("MIDI"), "Program").toInt(), 127), readChain(s.firstChildElement("RSE").firstChildElement("EffectChain"))};
        else if (k == "Automations") { for (auto a = c.firstChildElement("Automation"); !a.isNull(); a = a.nextSiblingElement("Automation")) if (txt(a, "Type") == "Sound") ch << qMakePair(SoundChange{txt(a, "Bar").toInt(), txt(a, "Position").toDouble(), -1}, txt(a, "Value")); }
        else if (k == "RSE") { t.stripParams = txt(c.firstChildElement("ChannelStrip"), "Parameters").split(' ', Qt::SkipEmptyParts); if (t.stripParams.size() >= 13) { t.pan = t.stripParams[11].toDouble(); t.volume = t.stripParams[12].toDouble(); for (int i = 0; i < 9; ++i) t.eq[i] = t.stripParams[i].toDouble(); t.eqOn = t.stripParams[9].toDouble() > .75; }
            auto au = c.firstChildElement("ChannelStrip").firstChildElement("Automations"); for (auto a = au.firstChildElement("Automation"); !a.isNull(); a = a.nextSiblingElement("Automation")) { const QString ty = txt(a, "Type"); if (ty != "DSPParam_11" && ty != "DSPParam_12") { t.stripExtra << rawXml(a); continue; } t.mixChanges << MixChange{txt(a, "Bar").toInt(), txt(a, "Position").toDouble(), ty == "DSPParam_11", qBound(0.0, txt(a, "Value").toDouble(), 1.0), txt(a, "Linear") == "true"}; } }
        else if (k != "PartSounding") t.extra << rawXml(c);
        else { t.transpose = 0; int tp = txt(c, "TranspositionPitch").toInt(); t.transpose = tp; }
    });
    std::stable_sort(sets.begin(), sets.end(), [](auto &a, auto &b) { return a.second < b.second; });
    if (t.perc) { for (auto &s : sets) readArtics(t, s.first, s.second); if (gp6Gm || t.artics.isEmpty()) { t.artics = defaultDrumKit(); t.rawInstrumentSet.clear(); } }
    if (t.staves.isEmpty()) t.staves << loose;
    for (auto &s : t.staves) if (t.perc) s.tuning.clear();
    if (t.sounds.isEmpty()) t.sounds << gmSound(prog, t.perc);
    if (!gp7) { t.stringed = true; t.palmMute = .3; }  // los formatos anteriores siempre tratan la guitarra como instrumento de cuerdas
    for (auto &c : ch) for (int i = t.sounds.size() - 1; i >= 0; --i) if (c.second == t.sounds[i].key()) c.first.sound = i;
    for (auto &c : ch) if (c.first.sound >= 0) t.soundChanges << c.first;
    t.normalize();
    t.showTab = t.staves[0].stringed();
    return t;
}

Score parseGpif(const QByteArray &xml) {
    QDomDocument doc; if (auto r = doc.setContent(xml); !r) throw FormatError{"El XML de la partitura no es válido: " + r.errorMessage};
    auto root = doc.documentElement(); if (root.tagName() != "GPIF") throw FormatError{"El archivo no contiene una partitura GPIF"};
    Score s;
    static const QSet<QString> known{"GPVersion", "GPRevision", "Encoding", "Score", "MasterTrack", "Tracks", "MasterBars", "Bars", "Voices", "Beats", "Notes", "Rhythms"};
    const auto bt = root.firstChildElement("BackingTrack"); const bool local = !bt.isNull() && txt(bt, "Source") == "Local"; QString assetXml;
    if (local) for (auto a = root.firstChildElement("Assets").firstChildElement("Asset"); !a.isNull(); a = a.nextSiblingElement("Asset")) if (a.attribute("id") == txt(bt, "AssetId")) { auto &u = s.audio; u.present = true; u.original = txt(a, "OriginalFilePath"); u.hash = txt(a, "OriginalFileSha1"); u.file = txt(a, "EmbeddedFilePath"); u.name = txt(bt, "Name"); u.shortName = txt(bt, "ShortName"); u.color = txt(bt, "Color"); u.enabled = txt(bt, "Enabled") != "false"; u.mute = txt(bt, "PlaybackState") == "Mute"; u.solo = txt(bt, "PlaybackState") == "Solo"; u.strip = txt(bt.firstChildElement("ChannelStrip"), "Parameters").split(' ', Qt::SkipEmptyParts); if (u.strip.size() > 12) { u.pan = u.strip[11].toDouble(); u.volume = u.strip[12].toDouble(); } u.filter = txt(bt, "Filter").toInt(); u.zoom = txt(bt, "FramesPerPixel").toInt(); u.padding = txt(bt, "FramePadding").toLongLong(); u.semitones = txt(bt, "Semitones").toInt(); u.cents = txt(bt, "Cents").toInt(); }
    each(root, [&](const QDomElement &e, const QString &t) { if (!known.contains(t) && !(s.audio.present && (t == "BackingTrack" || t == "Assets"))) s.extraRoot << rawXml(e); });
    each(root.firstChildElement("Score"), [&](const QDomElement &e, const QString &t) {
        QString v = e.text(); static const QHash<QString, QString Score::*> f{{"Title", &Score::title}, {"SubTitle", &Score::subtitle}, {"Artist", &Score::artist}, {"Album", &Score::album}, {"Words", &Score::words}, {"Music", &Score::music}, {"WordsAndMusic", &Score::wordsMusic}, {"Copyright", &Score::copyright}, {"Tabber", &Score::tabber}, {"Instructions", &Score::instructions}, {"Notices", &Score::notices}};
        if (auto m = f.value(t)) s.*m = v; else s.extraScore << rawXml(e);
    });
    auto mt = root.firstChildElement("MasterTrack"); QStringList order = txt(mt, "Tracks").split(' ', Qt::SkipEmptyParts);
    each(mt, [&](const QDomElement &e, const QString &t) {
        if (t == "Anacrusis") s.anacrusis = true;
        else if (t == "Automations") for (auto a = e.firstChildElement("Automation"); !a.isNull(); a = a.nextSiblingElement("Automation")) {
            if (s.audio.present && txt(a, "Type") == "SyncPoint") { auto v = a.firstChildElement("Value"); s.audio.sync << SyncPoint{txt(v, "BarIndex").toInt(), txt(v, "BarOccurrence").toInt(), txt(a, "Position").toDouble(), txt(v, "ModifiedTempo").toDouble(), txt(v, "FrameOffset").toLongLong()}; continue; }
            if (txt(a, "Type") != "Tempo") { s.extraAutomations << rawXml(a); continue; }
            auto v = txt(a, "Value").split(' ', Qt::SkipEmptyParts); Tempo tp{txt(a, "Bar").toInt(), txt(a, "Position").toDouble(), v.value(0).toDouble(), v.value(1, "2").toInt(), txt(a, "Linear") == "true", txt(a, "Visible") != "false", txt(a, "Text")};
            if (tp.bpm > 0) s.tempos << tp;
        }
        else if (t == "RSE") each(e, [&](const QDomElement &c, const QString &k) { if (k == "Master") s.master = readChain(c); else s.masterExtra += rawXml(c); });
        else if (t != "Tracks") s.extraMaster << rawXml(e);
    });
    std::stable_sort(s.tempos.begin(), s.tempos.end(), [](auto &a, auto &b) { return a.bar + a.pos < b.bar + b.pos; });
    if (s.tempos.isEmpty()) s.tempos << Tempo{};
    QHash<QString, Track> tracks; for (auto e = root.firstChildElement("Tracks").firstChildElement("Track"); !e.isNull(); e = e.nextSiblingElement("Track")) { if (order.isEmpty() || !order.contains(e.attribute("id"))) order << e.attribute("id"); tracks[e.attribute("id")] = readTrack(e); }
    for (auto &id : order) if (tracks.contains(id)) s.tracks << tracks[id];

    auto index = [&](const char *coll, const char *tag) { QHash<QString, QDomElement> h; for (auto e = root.firstChildElement(coll).firstChildElement(tag); !e.isNull(); e = e.nextSiblingElement(tag)) h[e.attribute("id")] = e; return h; };
    auto xb = index("Bars", "Bar"), xv = index("Voices", "Voice"), xe = index("Beats", "Beat"), xn = index("Notes", "Note"), xr = index("Rhythms", "Rhythm");
    QHash<QString, Beat> rh; static const QHash<QString, int> nv{{"Whole", 1}, {"Half", 2}, {"Quarter", 4}, {"Eighth", 8}, {"16th", 16}, {"32nd", 32}, {"64th", 64}, {"128th", 128}, {"256th", 256}};
    for (auto it = xr.begin(); it != xr.end(); ++it) { Beat b; b.dur = nv.value(txt(*it, "NoteValue"), 4); b.dots = it->firstChildElement("AugmentationDot").attribute("count").toInt();
        if (auto p = it->firstChildElement("PrimaryTuplet"); !p.isNull()) { b.tn = qMax(1, p.attribute("num").toInt()); b.td = qMax(1, p.attribute("den").toInt()); }
        if (auto p = it->firstChildElement("SecondaryTuplet"); !p.isNull()) { b.sn = qMax(1, p.attribute("num").toInt()); b.sd = qMax(1, p.attribute("den").toInt()); } rh[it.key()] = b; }

    for (auto m = root.firstChildElement("MasterBars").firstChildElement("MasterBar"); !m.isNull(); m = m.nextSiblingElement("MasterBar")) {
        MasterBar mb; QStringList bars;
        each(m, [&](const QDomElement &e, const QString &t) {
            if (t == "Key") { mb.key = txt(e, "AccidentalCount").toInt(); mb.minor = txt(e, "Mode") == "Minor"; }
            else if (t == "Time") { auto p = e.text().split('/'); mb.num = qBound(1, p.value(0).toInt(), 64); mb.den = qBound(1, p.value(1).toInt(), 64); }
            else if (t == "Bars") bars = e.text().split(' ', Qt::SkipEmptyParts);
            else if (t == "Repeat") { mb.repeatStart = e.attribute("start") == "true"; if (e.attribute("end") == "true") mb.repeatEnd = qMax(2, e.attribute("count").toInt()); }
            else if (t == "AlternateEndings") for (int i : ints(e.text())) mb.endings |= 1 << (i - 1);
            else if (t == "Section") { mb.hasSection = true; mb.sectionLetter = txt(e, "Letter").trimmed(); mb.section = txt(e, "Text").trimmed(); }
            else if (t == "TripletFeel") mb.triplet = e.text();
            else if (t == "DoubleBar") mb.doubleBar = true; else if (t == "FreeTime") mb.freeTime = true;
            else if (t == "Directions") each(e, [&](const QDomElement &d, const QString &k) { (k == "Target" ? mb.targets : mb.jumps) << d.text(); });
            else if (t == "Fermatas") each(e, [&](const QDomElement &f, const QString &) { const auto o = txt(f, "Offset").split('/'); mb.fermatas << Fermata{txt(f, "Type"), o.value(0).toInt(), qMax(1, o.value(1, "1").toInt()), txt(f, "Length").toDouble()}; });
            else mb.extra << rawXml(e);
        });
        s.bars << mb; int bi = 0;
        for (auto &t : s.tracks) for (auto &st : t.staves) {
            Bar b; auto e = xb.value(bars.value(bi++));
            each(e, [&](const QDomElement &c, const QString &k) {
                if (k == "Clef") b.clef = c.text(); else if (k == "Ottavia") b.ottavia = c.text(); else if (k == "SimileMark") b.simile = c.text();
                else if (k == "Voices") { auto ids = c.text().split(' ', Qt::SkipEmptyParts);
                    for (int v = 0; v < ids.size() && v < 4; ++v) for (auto &bid : txt(xv.value(ids[v]), "Beats").split(' ', Qt::SkipEmptyParts)) {
                        auto it = xe.find(bid); if (it == xe.end()) continue; QList<QPair<int, int>> ev; Beat be = readBeat(*it, xn, rh, ev);
                        for (int i = 0; i < be.notes.size(); ++i) if (t.perc) {
                            static const int m6[17][3] = {{35, 35, 35}, {38, 91, 37}, {99, 100, 99}, {56, 100, 56}, {102, 103, 102}, {43, 43, 43}, {45, 45, 45}, {47, 47, 47}, {48, 48, 48}, {50, 50, 50}, {42, 92, 46}, {44, 44, 44}, {57, 98, 57}, {49, 97, 49}, {55, 95, 55}, {51, 93, 127}, {52, 96, 52}};
                            auto &n = be.notes[i]; if (ev[i].first >= 0 && ev[i].first < 17) n.artic = articulationFor(t, m6[ev[i].first][qBound(0, ev[i].second, 2)]);
                            else if (n.artic < 0 || n.artic >= t.artics.size()) n.artic = articulationFor(t, n.midi >= 0 ? n.midi : n.fret);
                            n.midi = -1; n.string = -1;
                        }
                        b.voices[v].beats << be; } }
                else b.extra << rawXml(c);
            });
            if (b.voices[0].beats.isEmpty()) b.voices[0].beats << Beat{};
            st.bars << b;
        }
    }
    // GP6 omite la afinación cuando es la estándar, aunque las notas usen cuerda y traste.
    for (auto &t : s.tracks) for (auto &st : t.staves) if (!t.perc && st.tuning.isEmpty()) { bool str = false; for (auto &b : st.bars) for (auto &v : b.voices) for (auto &be : v.beats) for (auto &n : be.notes) str |= n.string >= 0; if (str) { st.tuning = {40, 45, 50, 55, 59, 64}; t.showTab = true; } }
    if (s.bars.isEmpty()) throw FormatError{"La partitura no tiene compases"};
    return s;
}
