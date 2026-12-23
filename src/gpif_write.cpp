// Escritor de GPIF y punto de entrada de carga y guardado.
#include "formats.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QtEndian>

// XML 1.0 no admite caracteres de control; algunos GP5 antiguos los traen en los nombres.
static QString clean(QString s) { s.removeIf([](QChar c) { return c.unicode() < 0x20 && c != '\n' && c != '\t'; }); return s.remove(QChar(0xFFFE)).remove(QChar(0xFFFF)); }
static QString esc(const QString &s) { return clean(s).toHtmlEscaped(); }
static QString cd(const QString &s) { return "<![CDATA[" + clean(s).replace("]]>", "]]]]><![CDATA[>") + "]]>"; }
static QString prop(const char *n, const QString &inner) { return QString("<Property name=\"%1\">%2</Property>").arg(n, inner); }
static QString en(const char *n) { return prop(n, "<Enable/>"); }
static QString fl(const char *n, double v) { return prop(n, "<Float>" + QString::number(v, 'f', 6) + "</Float>"); }

static QString pitch(const char *name, int midi, int key, const Note &n) {
    auto s = theory::spell(midi, key, &n); static const char *st = "CDEFGAB"; static const char *ac[] = {"bb", "b", "", "#", "x"};
    return prop(name, QString("<Pitch><Step>%1</Step><Accidental>%2</Accidental><Octave>%3</Octave></Pitch>").arg(QChar(st[s.step % 7]), ac[s.alt + 2]).arg(s.step / 7));
}

static QString noteXml(const Track &t, const Staff &st, const Note &n, int key) {
    QString x, p; int midi = theory::sounding(t, st, n);
    x += QString("<InstrumentArticulation>%1</InstrumentArticulation>").arg(t.perc ? n.artic : 0);
    if (n.ghost) x += "<AntiAccent>Normal</AntiAccent>"; if (n.letRing) x += "<LetRing/>";
    if (n.vibrato) x += n.vibrato == 2 ? "<Vibrato>Wide</Vibrato>" : "<Vibrato>Slight</Vibrato>";
    if (n.tieOrigin || n.tieDest) x += QString("<Tie origin=\"%1\" destination=\"%2\"/>").arg(n.tieOrigin ? "true" : "false", n.tieDest ? "true" : "false");
    if (n.accent) x += QString("<Accent>%1</Accent>").arg(n.accent); if (n.trill >= 0) x += QString("<Trill>%1</Trill>").arg(n.trill);
    if (!n.leftFinger.isEmpty()) x += "<LeftFingering>" + esc(n.leftFinger) + "</LeftFingering>"; if (!n.rightFinger.isEmpty()) x += "<RightFingering>" + esc(n.rightFinger) + "</RightFingering>";
    if (!n.ornament.isEmpty()) x += "<Ornament>" + esc(n.ornament) + "</Ornament>"; x += n.extra.join("");
    if (!t.perc) { p += pitch("ConcertPitch", midi, key, n) + pitch("TransposedPitch", midi - t.transpose, key, n); if (n.string >= 0) p += prop("Fret", QString("<Fret>%1</Fret>").arg(n.fret)) + prop("String", QString("<String>%1</String>").arg(n.string)); p += prop("Midi", QString("<Number>%1</Number>").arg(midi)); }
    if (n.dead) p += en("Muted"); if (n.palmMute) p += en("PalmMuted"); if (n.hopoOrigin) p += en("HopoOrigin"); if (n.hopoDest) p += en("HopoDestination"); if (n.lhTap) p += en("LeftHandTapped"); if (n.tapped) p += en("Tapped"); if (n.showString) p += en("ShowStringNumber");
    if (n.slide) p += prop("Slide", QString("<Flags>%1</Flags>").arg(n.slide));
    if (n.harm != Harm::None) { static const char *h[] = {"NoHarmonic", "Natural", "Artificial", "Pinch", "Tap", "Semi", "Feedback"}; p += en("Harmonic") + prop("HarmonicFret", "<HFret>" + QString::number(n.hfret, 'f', 6) + "</HFret>") + prop("HarmonicType", QString("<HType>%1</HType>").arg(h[int(n.harm)])); }
    if (n.bend.on) { auto &b = n.bend; p += en("Bended") + fl("BendOriginOffset", b.oOff) + fl("BendOriginValue", b.origin) + fl("BendMiddleOffset1", b.mOff1) + fl("BendMiddleOffset2", b.mOff2) + fl("BendMiddleValue", b.middle) + fl("BendDestinationOffset", b.dOff) + fl("BendDestinationValue", b.dest); }
    return x + "<Properties>" + p + n.extraProps.join("") + "</Properties>";
}

static QString beatXml(const Beat &b, int rhythm, const QString &noteIds) {
    static const char *dy[] = {"PPP", "PP", "P", "MP", "MF", "F", "FF", "FFF"}; QString x, p;
    x += QString("<Dynamic>%1</Dynamic><Rhythm ref=\"%2\"/>").arg(dy[qBound(0, b.dyn, 7)]).arg(rhythm);
    if (!noteIds.isEmpty()) x += "<Notes>" + noteIds + "</Notes>"; if (b.grace) x += b.grace == 2 ? "<GraceNotes>OnBeat</GraceNotes>" : "<GraceNotes>BeforeBeat</GraceNotes>";
    if (!b.text.isEmpty()) x += "<FreeText>" + cd(b.text) + "</FreeText>"; if (!b.chord.isEmpty()) x += "<Chord>" + cd(b.chord) + "</Chord>";
    if (b.arpeggio) x += b.arpeggio == 2 ? "<Arpeggio>Up</Arpeggio>" : "<Arpeggio>Down</Arpeggio>"; if (b.tremolo) x += b.tremolo == 8 ? "<Tremolo>1/2</Tremolo>" : b.tremolo == 16 ? "<Tremolo>1/4</Tremolo>" : "<Tremolo>1/8</Tremolo>";
    if (b.fade) x += QString("<Fadding>%1</Fadding>").arg(b.fade == 1 ? "FadeIn" : b.fade == 2 ? "FadeOut" : "VolumeSwell"); if (b.wah) x += b.wah == 1 ? "<Wah>Open</Wah>" : "<Wah>Closed</Wah>"; if (b.hairpin) x += b.hairpin == 1 ? "<Hairpin>Crescendo</Hairpin>" : "<Hairpin>Decrescendo</Hairpin>";
    if (!b.ottavia.isEmpty()) x += "<Ottavia>" + b.ottavia + "</Ottavia>"; if (b.deadSlap) x += "<DeadSlapped/>"; if (b.golpe) x += b.golpe == 2 ? "<Golpe>Thumb</Golpe>" : "<Golpe>Finger</Golpe>";
    if (!b.lyrics.isEmpty()) { x += "<Lyrics>"; for (auto &l : b.lyrics) x += "<Line>" + cd(l) + "</Line>"; x += "</Lyrics>"; }
    if (b.whammy.on) { auto &w = b.whammy; x += QString("<Whammy originValue=\"%1\" middleValue=\"%2\" destinationValue=\"%3\" originOffset=\"%4\" middleOffset1=\"%5\" middleOffset2=\"%6\" destinationOffset=\"%7\"/>").arg(w.origin, 0, 'f', 6).arg(w.middle, 0, 'f', 6).arg(w.dest, 0, 'f', 6).arg(w.oOff, 0, 'f', 6).arg(w.mOff1, 0, 'f', 6).arg(w.mOff2, 0, 'f', 6).arg(w.dOff, 0, 'f', 6); }
    x += b.extra.join("");
    if (b.brush) p += prop("Brush", b.brush == 2 ? "<Direction>Up</Direction>" : "<Direction>Down</Direction>"); if (b.pick) p += prop("PickStroke", b.pick == 2 ? "<Direction>Up</Direction>" : "<Direction>Down</Direction>");
    if (b.barre) p += prop("BarreFret", QString("<Fret>%1</Fret>").arg(b.barre)) + prop("BarreString", QString("<String>%1</String>").arg(int(b.halfBarre))); if (b.slap) p += en("Slapped"); if (b.pop) p += en("Popped"); if (b.barVibrato) p += prop("VibratoWTremBar", b.barVibrato == 2 ? "<Strength>Wide</Strength>" : "<Strength>Slight</Strength>"); if (!b.rasgueado.isEmpty()) p += prop("Rasgueado", "<Rasgueado>" + esc(b.rasgueado) + "</Rasgueado>");
    return x + "<Properties>" + p + b.extraProps.join("") + "</Properties>";
}

static QString num(double v) { return QString::number(v, 'g', 6); }
// Guitar Pro no conoce los efectos propios: en su lugar va una ranura vacía y se guardan en un archivo aparte dentro del .gp.
static bool own(const Fx &f) { return f.id.startsWith("T_"); }
static QString chainXml(const QList<Fx> &c, int lanes) {
    QString x; for (int i = 0; i < qMax(lanes, int(c.size())); ++i) { if (i >= c.size() || c[i].id.isEmpty() || own(c[i])) { x += "<Effect/>"; continue; } QStringList p; for (double v : c[i].p) p << num(v); x += "<Effect id=\"" + esc(c[i].id) + "\">" + (c[i].on ? "" : "<ByPass/>") + "<Parameters>" + p.join(' ') + "</Parameters>" + c[i].extra + "</Effect>"; } return x;
}
static QString soundXml(const Sound &s) {
    QList<Fx> c = s.chain; for (auto &f : c) if (own(f)) f = Fx{}; while (!c.isEmpty() && c.last().id.isEmpty()) c.removeLast(); if (!s.raw.isEmpty() && chainOf(s.raw) == c) return s.raw;
    const QString fx = "<EffectChain>" + chainXml(c, kSlots) + "</EffectChain>";
    if (!s.raw.isEmpty()) { QString r = s.raw; int a = r.indexOf("<EffectChain>"), b = r.indexOf("</EffectChain>"); if (a >= 0 && b > a) return r.replace(a, b + 14 - a, fx); if (a = r.indexOf("<EffectChain/>"); a >= 0) return r.replace(a, 14, fx); if (a = r.indexOf("</RSE>"); a >= 0) return r.insert(a, fx); }
    QString x = QString("<Sound><Name>%1</Name><Label>%1</Label><Path>%2</Path><Role>%3</Role><MIDI><LSB>0</LSB><MSB>0</MSB><Program>%4</Program></MIDI>").arg(cd(s.name), cd(s.path), esc(s.role)).arg(s.program); const QString patch = soundPatch(s);
    if (!patch.isEmpty() || !c.isEmpty()) x += "<RSE><SoundbankPatch>" + patch + "</SoundbankPatch><Pickups><OverloudPosition>0</OverloudPosition><Volumes>1 1</Volumes><Tones>1 1</Tones></Pickups>" + fx + "</RSE>"; return x + "</Sound>";
}

void renameSound(Sound &s, const QString &name) { s.name = name; if (s.raw.isEmpty()) return; for (const char *t : {"Name", "Label"}) { const QString a = QString("<%1>").arg(t), b = QString("</%1>").arg(t); const int i = s.raw.indexOf(a), j = s.raw.indexOf(b); if (i >= 0 && j > i) s.raw.replace(i, j - i, a + cd(name)); } }

static QString trackXml(const Track &t, int id) {
    QString x = QString("<Track id=\"%1\"><Name>%2</Name><ShortName>%3</ShortName><Color>%4 %5 %6</Color>").arg(id).arg(cd(t.name), cd(t.shortName)).arg(t.color.red()).arg(t.color.green()).arg(t.color.blue());
    bool conn = false, hasLyr = false;
    for (auto &e : t.extra) { if (e.startsWith("<GeneralMidi")) continue; if (e.startsWith("<MidiConnection") || e.startsWith("<MIDISettings")) conn = true; if (e.startsWith("<Lyrics")) hasLyr = true; x += e; }
    if (t.autoLetRing) x += "<LetRingThroughout/>"; if (t.autoBrush) x += "<AutoBrush/>"; x += "<PalmMute>" + num(t.palmMute) + "</PalmMute>"; if (t.accentuation > 0) x += "<AutoAccentuation>" + num(t.accentuation) + "</AutoAccentuation>"; x += "<PlayingStyle>" + esc(t.style) + "</PlayingStyle>"; if (t.stringed) x += "<UseOneChannelPerString/>";
    if (!t.rawInstrumentSet.isEmpty()) x += t.rawInstrumentSet;
    else if (t.perc) {
        x += "<InstrumentSet><Name>Drums</Name><Type>drumKit</Type><LineCount>5</LineCount><Elements>";
        for (auto &a : t.artics) { QString in; for (int i : a.in) in += (in.isEmpty() ? "" : " ") + QString::number(i); x += QString("<Element><Name>%1</Name><Type>%2</Type><SoundbankName></SoundbankName><Articulations><Articulation><Name>%3</Name><StaffLine>%4</StaffLine><Noteheads>%5</Noteheads><TechniquePlacement>outside</TechniquePlacement><TechniqueSymbol></TechniqueSymbol><InputMidiNumbers>%6</InputMidiNumbers><OutputRSESound></OutputRSESound><OutputMidiNumber>%7</OutputMidiNumber></Articulation></Articulations></Element>").arg(esc(a.element), esc(a.elementType), esc(a.name)).arg(a.line).arg(a.heads.join(' '), in).arg(a.out); }
        x += "</Elements></InstrumentSet>";
    } else x += QString("<InstrumentSet><Name>%1</Name><Type>%2</Type><LineCount>5</LineCount><Elements><Element><Name>Pitched</Name><Type>pitched</Type><SoundbankName></SoundbankName><Articulations><Articulation><Name></Name><StaffLine>0</StaffLine><Noteheads>noteheadBlack noteheadHalf noteheadWhole</Noteheads><TechniquePlacement>outside</TechniquePlacement><TechniqueSymbol></TechniqueSymbol><InputMidiNumbers></InputMidiNumbers><OutputRSESound></OutputRSESound><OutputMidiNumber>0</OutputMidiNumber></Articulation></Articulations></Element></Elements></InstrumentSet>").arg(esc(t.name), t.staves[0].stringed() ? (t.staves[0].tuning[0] < 35 ? "electricBass" : "steelGuitar") : "acousticPiano");
    int oct = t.transpose / 12, chr = t.transpose % 12; x += QString("<Transpose><Chromatic>%1</Chromatic><Octave>%2</Octave></Transpose>").arg(chr).arg(oct);
    QStringList sp = t.stripParams; if (sp.size() < 16) sp = QString("0.5 0.5 0.5 0.5 0.5 0.5 0.5 0.5 0.5 0 0.5 0.5 0.8 0.5 0.5 0.5").split(' '); sp[11] = num(t.pan); sp[12] = num(t.volume); for (int i = 0; i < 9; ++i) sp[i] = num(t.eq.value(i, .5)); if ((sp[9].toDouble() > .75) != t.eqOn) sp[9] = t.eqOn ? "1" : "0";
    QString strip; auto mixAuto = [&](int bar, double pos, bool pan, double v, bool lin) { strip += QString("<Automation><Type>DSPParam_%1</Type><Linear>%2</Linear><Bar>%3</Bar><Position>%4</Position><Visible>true</Visible><Value>%5</Value></Automation>").arg(pan ? 11 : 12).arg(lin ? "true" : "false").arg(bar).arg(num(pos), num(v)); };
    for (bool pan : {true, false}) if (std::none_of(t.mixChanges.begin(), t.mixChanges.end(), [&](auto &c) { return c.pan == pan && !c.bar && c.pos <= 0; })) mixAuto(0, 0, pan, pan ? t.pan : t.volume, false);
    for (auto &c : t.mixChanges) mixAuto(c.bar, c.pos, c.pan, c.value, c.linear); strip = "<Automations>" + strip + t.stripExtra.join("") + "</Automations>";
    x += "<RSE><ChannelStrip version=\"E56\"><Parameters>" + sp.join(' ') + "</Parameters>" + strip + "</ChannelStrip></RSE>";
    x += t.rse ? "<AudioEngineState>RSE</AudioEngineState>" : "<AudioEngineState>MIDI</AudioEngineState>"; if (!conn) x += QString("<MidiConnection><Port>0</Port><PrimaryChannel>%1</PrimaryChannel><SecondaryChannel>%2</SecondaryChannel><ForeOneChannelPerString>false</ForeOneChannelPerString></MidiConnection>").arg(t.perc ? 9 : (id * 2) % 9).arg(t.perc ? 9 : (id * 2 + 1) % 9);
    x += QString("<PlaybackState>%1</PlaybackState>").arg(t.solo ? "Solo" : t.mute ? "Mute" : "Default");
    QString au; auto add = [&](int bar, double pos, int i) { au += QString("<Automation><Type>Sound</Type><Linear>false</Linear><Bar>%1</Bar><Position>%2</Position><Visible>true</Visible><Value>%3</Value></Automation>").arg(bar).arg(pos, 0, 'g', 8).arg(cd(t.sounds[i].key())); };
    add(0, 0, qBound(0, t.sound, int(t.sounds.size()) - 1)); for (auto &c : t.soundChanges) add(c.bar, c.pos, c.sound);
    x += "<Sounds>"; for (auto &s : t.sounds) x += soundXml(s); x += "</Sounds><Automations>" + au + "</Automations>";
    if (!hasLyr) x += "<Lyrics dispatched=\"true\"/>";
    x += "<Staves>"; for (auto &s : t.staves) {
        x += "<Staff><Properties>" + prop("CapoFret", QString("<Fret>%1</Fret>").arg(s.capo)); QString pi; for (int m : s.tuning) pi += (pi.isEmpty() ? "" : " ") + QString::number(m);
        if (!pi.isEmpty()) x += prop("Tuning", QString("<Pitches>%1</Pitches><Instrument>Guitar</Instrument><Label>%2</Label><LabelVisible>true</LabelVisible>").arg(pi, cd(s.tuningName)));
        QString items; for (auto it = s.chords.begin(); it != s.chords.end(); ++it) {
            if (!it->raw.isEmpty()) { items += it->raw; continue; } QString fr; for (int i = 0; i < it->frets.size(); ++i) if (it->frets[i] >= 0) fr += QString("<Fret string=\"%1\" fret=\"%2\"/>").arg(i).arg(it->frets[i]);
            items += QString("<Item id=\"%1\" name=\"%2\"><Diagram stringCount=\"%3\" fretCount=\"5\" baseFret=\"%4\" barsStates=\"1 1 1 1 1\">%5<Property name=\"ShowName\" type=\"bool\" value=\"true\"/><Property name=\"ShowDiagram\" type=\"bool\" value=\"true\"/><Property name=\"ShowFingering\" type=\"bool\" value=\"true\"/></Diagram></Item>").arg(esc(it.key()), esc(it->name)).arg(it->frets.size()).arg(it->baseFret).arg(fr); }
        x += prop("DiagramCollection", "<Items>" + items + "</Items>") + prop("DiagramWorkingSet", "<Items>" + items + "</Items>") + s.extraProps.join("") + "</Properties></Staff>"; }
    return x + "</Staves></Track>";
}

static QString audioXml(const Score &s) {
    auto &u = s.audio; if (!u.present) return {}; QStringList p = u.strip; if (p.size() < 13) { p = QStringList(16, "0.500000"); p[9] = "0.000000"; } p[11] = QString::number(u.pan, 'f', 6); p[12] = QString::number(u.volume, 'f', 6);
    return "<BackingTrack><IconId>21</IconId><Color>" + esc(u.color) + "</Color><Name>" + cd(u.name) + "</Name><ShortName>" + cd(u.shortName) + "</ShortName><PlaybackState>" + (u.mute ? "Mute" : u.solo ? "Solo" : "Default") + "</PlaybackState><ChannelStrip><Parameters>" + p.join(' ') + "</Parameters></ChannelStrip><Enabled>" + (u.enabled ? "true" : "false") + QString("</Enabled><Source>Local</Source><AssetId>0</AssetId><YouTubeVideoUrl></YouTubeVideoUrl><Filter>%1</Filter><FramesPerPixel>%2</FramesPerPixel><FramePadding>%3</FramePadding><Semitones>%4</Semitones><Cents>%5</Cents></BackingTrack>").arg(u.filter).arg(u.zoom).arg(u.padding).arg(u.semitones).arg(u.cents);
}
static QString assetsXml(const Score &s) { auto &u = s.audio; return u.present ? "<Assets><Asset id=\"0\"><OriginalFilePath>" + cd(u.original) + "</OriginalFilePath><OriginalFileSha1>" + cd(u.hash) + "</OriginalFileSha1><EmbeddedFilePath>" + cd(u.file) + "</EmbeddedFilePath></Asset></Assets>" : QString(); }
static QString syncXml(const Score &s) { QString r; if (s.audio.present) for (auto &q : s.audio.sync) { double t = 120; for (auto &x : s.tempos) if (x.bar + x.pos <= q.bar + q.pos) t = x.bpm; r += QString("<Automation><Type>SyncPoint</Type><Linear>false</Linear><Bar>%1</Bar><Position>%2</Position><Visible>true</Visible><Value><BarIndex>%1</BarIndex><BarOccurrence>%3</BarOccurrence><ModifiedTempo>%4</ModifiedTempo><OriginalTempo>%5</OriginalTempo><FrameOffset>%6</FrameOffset></Value></Automation>").arg(q.bar).arg(q.pos, 0, 'g', 8).arg(q.occ).arg(q.tempo, 0, 'g', 8).arg(t, 0, 'g', 8).arg(q.frame); } return r; }
static QString roots(const Score &s, bool tail) { QString r; for (auto &x : s.extraRoot) if ((x.startsWith("<Assets") || x.startsWith("<ScoreViews")) == tail) if (!x.startsWith("<ScoreViews") || x.count("<ScoreView ") == s.tracks.size() + 1) r += x; return r; }
QByteArray writeGpif(const Score &s) {
    QString o = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<GPIF><GPVersion>7.6.0</GPVersion><GPRevision required=\"12021\" recommended=\"12023\">12025</GPRevision><Encoding><EncodingDescription>GP7</EncodingDescription></Encoding><Score>";
    auto f = [&](const char *t, const QString &v) { o += QString("<%1>").arg(t) + cd(v) + QString("</%1>\n").arg(t); };
    f("Title", s.title); f("SubTitle", s.subtitle); f("Artist", s.artist); f("Album", s.album); f("Words", s.words); f("Music", s.music); f("WordsAndMusic", s.wordsMusic); f("Copyright", s.copyright); f("Tabber", s.tabber); f("Instructions", s.instructions); f("Notices", s.notices);
    o += s.extraScore.join("") + "</Score><MasterTrack><Tracks>"; for (int i = 0; i < s.tracks.size(); ++i) o += (i ? " " : "") + QString::number(i); o += "</Tracks>"; if (s.anacrusis) o += "<Anacrusis/>"; o += "<Automations>";
    for (auto &t : s.tempos) o += QString("<Automation><Type>Tempo</Type><Linear>%1</Linear><Bar>%2</Bar><Position>%3</Position><Visible>%4</Visible>%5<Value>%6 %7</Value></Automation>").arg(t.linear ? "true" : "false").arg(t.bar).arg(t.pos, 0, 'g', 8).arg(t.visible ? "true" : "false", t.text.isEmpty() ? QString() : "<Text>" + cd(t.text) + "</Text>").arg(t.bpm, 0, 'g', 8).arg(t.unit);
    o += syncXml(s) + s.extraAutomations.join("") + "</Automations>" + s.extraMaster.join("") + (s.master.isEmpty() && s.masterExtra.isEmpty() ? QString() : "<RSE><Master>" + chainXml(s.master, 0) + "</Master>" + s.masterExtra + "</RSE>") + "</MasterTrack>" + audioXml(s) + roots(s, false) + "<Tracks>"; for (int i = 0; i < s.tracks.size(); ++i) o += trackXml(s.tracks[i], i) + "\n"; o += "</Tracks>";
    QString bars, voices, beats, notes, rhy, master; int nb = 0, nv = 0, ne = 0, nn = 0; QHash<QString, int> rid, bid, nid, vid;  // el formato comparte objetos idénticos
    auto rhythm = [&](const Beat &b) { static const QHash<int, QString> nm{{1, "Whole"}, {2, "Half"}, {4, "Quarter"}, {8, "Eighth"}, {16, "16th"}, {32, "32nd"}, {64, "64th"}, {128, "128th"}, {256, "256th"}};
        QString x = "<NoteValue>" + nm.value(b.dur, "Quarter") + "</NoteValue>"; if (b.dots) x += QString("<AugmentationDot count=\"%1\"/>").arg(b.dots); if (b.tn != b.td) x += QString("<PrimaryTuplet num=\"%1\" den=\"%2\"/>").arg(b.tn).arg(b.td); if (b.sn != b.sd) x += QString("<SecondaryTuplet num=\"%1\" den=\"%2\"/>").arg(b.sn).arg(b.sd);
        auto it = rid.find(x); if (it != rid.end()) return *it; int i = rid.size(); rid[x] = i; rhy += QString("<Rhythm id=\"%1\">").arg(i) + x + "</Rhythm>"; return i; };
    for (int i = 0; i < s.bars.size(); ++i) {
        auto &m = s.bars[i]; QString ids;
        for (auto &t : s.tracks) for (auto &st : t.staves) {
            const Bar b = i < st.bars.size() ? st.bars[i] : Bar{}; QString vs;
            for (int v = 0; v < 4; ++v) { if (v >= b.voices.size() || b.voices[v].beats.isEmpty()) { vs += (v ? " " : "") + QString("-1"); continue; } QString bs;
                for (auto &be : b.voices[v].beats) { QString ns; for (auto &n : be.notes) { QString x = noteXml(t, st, n, m.key); int id; if (auto it = nid.find(x); it != nid.end()) id = *it; else { id = nn++; nid[x] = id; notes += QString("<Note id=\"%1\">").arg(id) + x + "</Note>\n"; } ns += (ns.isEmpty() ? "" : " ") + QString::number(id); }
                    QString x = beatXml(be, rhythm(be), ns); int id; if (auto it = bid.find(x); it != bid.end()) id = *it; else { id = ne++; bid[x] = id; beats += QString("<Beat id=\"%1\">").arg(id) + x + "</Beat>\n"; } bs += (bs.isEmpty() ? "" : " ") + QString::number(id); }
                int id; if (auto it = vid.find(bs); it != vid.end()) id = *it; else { id = nv++; vid[bs] = id; voices += QString("<Voice id=\"%1\"><Beats>%2</Beats></Voice>\n").arg(id).arg(bs); } vs += (v ? " " : "") + QString::number(id); }
            bars += QString("<Bar id=\"%1\"><Clef>%2</Clef>").arg(nb).arg(b.clef) + (b.ottavia.isEmpty() ? "" : "<Ottavia>" + b.ottavia + "</Ottavia>") + (b.simile.isEmpty() ? "" : "<SimileMark>" + b.simile + "</SimileMark>") + "<Voices>" + vs + "</Voices>" + b.extra.join("") + "</Bar>\n"; ids += (ids.isEmpty() ? "" : " ") + QString::number(nb++);
        }
        master += QString("<MasterBar><Key><AccidentalCount>%1</AccidentalCount><Mode>%2</Mode><TransposeAs>%3</TransposeAs></Key><Time>%4/%5</Time>").arg(m.key).arg(m.minor ? "Minor" : "Major", m.key < 0 ? "Flats" : "Sharps").arg(m.num).arg(m.den);
        if (m.repeatStart || m.repeatEnd) master += QString("<Repeat start=\"%1\" end=\"%2\" count=\"%3\"/>").arg(m.repeatStart ? "true" : "false", m.repeatEnd ? "true" : "false").arg(m.repeatEnd);
        if (m.endings) { QString e; for (int k = 0; k < 8; ++k) if (m.endings & 1 << k) e += (e.isEmpty() ? "" : " ") + QString::number(k + 1); master += "<AlternateEndings>" + e + "</AlternateEndings>"; }
        if (m.hasSection) master += "<Section><Letter>" + cd(m.sectionLetter) + "</Letter><Text>" + cd(m.section) + "</Text></Section>"; if (m.triplet != "NoTripletFeel") master += "<TripletFeel>" + m.triplet + "</TripletFeel>"; if (m.doubleBar) master += "<DoubleBar/>"; if (m.freeTime) master += "<FreeTime/>";
        if (!m.targets.isEmpty() || !m.jumps.isEmpty()) { master += "<Directions>"; for (auto &x : m.targets) master += "<Target>" + x + "</Target>"; for (auto &x : m.jumps) master += "<Jump>" + x + "</Jump>"; master += "</Directions>"; }
        if (!m.fermatas.isEmpty()) { master += "<Fermatas>"; for (auto &f : m.fermatas) master += QString("<Fermata><Type>%1</Type><Offset>%2/%3</Offset><Length>%4</Length></Fermata>").arg(esc(f.type)).arg(f.num).arg(f.den).arg(num(f.length)); master += "</Fermatas>"; }
        master += "<Bars>" + ids + "</Bars>" + m.extra.join("") + "</MasterBar>\n";
    }
    o += "<MasterBars>" + master + "</MasterBars><Bars>" + bars + "</Bars><Voices>" + voices + "</Voices><Beats>" + beats + "</Beats><Notes>" + notes + "</Notes><Rhythms>" + rhy + "</Rhythms>" + assetsXml(s) + roots(s, true) + "</GPIF>";
    return o.toUtf8();
}

// Efectos propios: pista, sonido y ranura. Solo se aplican si la ranura sigue vacía.
static const char *kOwn = "Content/" APP_ID ".json";
static QByteArray ownJson(const Score &s) {
    QJsonArray a; for (int t = 0; t < s.tracks.size(); ++t) for (int i = 0; i < s.tracks[t].sounds.size(); ++i) { auto &so = s.tracks[t].sounds[i]; for (int k = 0; k < so.chain.size(); ++k) if (own(so.chain[k])) { QJsonArray p; for (double v : so.chain[k].p) p << v; a << QJsonObject{{"pista", t}, {"sonido", so.key()}, {"ranura", k}, {"efecto", so.chain[k].id}, {"activo", so.chain[k].on}, {"valores", p}}; } }
    QJsonArray b; for (int t = 0; t < s.tracks.size(); ++t) for (auto &so : s.tracks[t].sounds) if (!so.bank.isEmpty()) b << QJsonObject{{"pista", t}, {"sonido", so.key()}, {"banco", so.bank}};
    if (a.isEmpty() && b.isEmpty()) return {}; QJsonObject o{{"version", 1}}; if (!a.isEmpty()) o["efectos"] = a; if (!b.isEmpty()) o["bancos"] = b; return QJsonDocument(o).toJson(QJsonDocument::Compact);
}
static void readOwn(Score &s, const QByteArray &d) {
    for (auto v : QJsonDocument::fromJson(d).object()["bancos"].toArray()) { const auto o = v.toObject(); const int t = o["pista"].toInt(-1); if (t < 0 || t >= s.tracks.size()) continue; for (auto &so : s.tracks[t].sounds) if (so.bank.isEmpty() && so.key() == o["sonido"].toString()) { so.bank = o["banco"].toString().left(32); break; } }
    for (auto v : QJsonDocument::fromJson(d).object()["efectos"].toArray()) { const auto o = v.toObject(); const int t = o["pista"].toInt(-1), k = o["ranura"].toInt(-1); if (t < 0 || t >= s.tracks.size() || k < 0 || k >= kSlots) continue; for (auto &so : s.tracks[t].sounds) if (so.key() == o["sonido"].toString()) { while (so.chain.size() <= k) so.chain << Fx{}; if (!so.chain[k].id.isEmpty()) break; Fx f; f.id = o["efecto"].toString(); if (!own(f)) break; f.on = o["activo"].toBool(true); for (auto x : o["valores"].toArray()) f.p << qBound(0.0, x.toDouble(), 1.0); so.chain[k] = f; break; } }
    for (auto &t : s.tracks) for (auto &so : t.sounds) while (!so.chain.isEmpty() && so.chain.last().id.isEmpty()) so.chain.removeLast();
}

Score loadScore(const QString &path) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly)) throw FormatError{"No se pudo abrir el archivo: " + f.errorString()};
    if (f.size() > 512LL * 1024 * 1024) throw FormatError{"El archivo es demasiado grande"};
    const QByteArray d = f.readAll();
    if (d.startsWith("PK")) { auto m = unzip(d); if (!m.contains("Content/score.gpif")) throw FormatError{"No es un archivo de Guitar Pro 7 u 8"}; Score s = parseGpif(m["Content/score.gpif"]); m.remove("Content/score.gpif"); readOwn(s, m.value(kOwn)); m.remove(kOwn); s.files = m;
        // PartConfiguration: por cada vista, qué notaciones muestra cada pista (1 pentagrama, 2 tablatura). La primera vista es la multipista.
        const QByteArray pc = m.value("Content/PartConfiguration"); if (pc.size() >= 9 && qFromBigEndian<qint32>(pc.constData()) > 0) { int n = qFromBigEndian<qint32>(pc.constData() + 5); if (n == s.tracks.size() && 9 + n <= pc.size()) for (int i = 0; i < n; ++i) { int f = quint8(pc[9 + i]); auto &t = s.tracks[i]; t.showStd = f & 1; t.showTab = (f & 2) && t.staves[0].stringed(); if (!t.showStd && !t.showTab) t.showStd = true; } }
        return s; }
    if (d.startsWith("BCF")) { auto m = readGpx(d); if (!m.contains("score.gpif")) throw FormatError{"El archivo GPX no contiene partitura"}; return parseGpif(m["score.gpif"]); }
    if (d.size() > 20 && d.mid(1, 14) == "FICHIER GUITAR") return parseGp345(d);
    throw FormatError{"Formato no reconocido. " APP_NAME " abre archivos .gp, .gpx, .gp5, .gp4 y .gp3."};
}

void saveGp(const Score &s, const QString &path) {
    FileMap m = s.files; m["Content/score.gpif"] = writeGpif(s); if (const auto j = ownJson(s); !j.isEmpty()) m[kOwn] = j; if (!m.contains("VERSION")) m["VERSION"] = "7.0";
    { QByteArray pc; auto be = [&](qint32 v) { v = qToBigEndian(v); pc.append(reinterpret_cast<char *>(&v), 4); }; auto fl = [&](const Track &t) { pc.append(char((t.showStd ? 1 : 0) | (t.showTab ? 2 : 0))); }; be(s.tracks.size() + 1); pc.append('\0'); be(s.tracks.size()); for (auto &t : s.tracks) fl(t); for (auto &t : s.tracks) { pc.append('\0'); be(1); fl(t); } be(1); m["Content/PartConfiguration"] = pc; }
    // Las vistas guardadas por Guitar Pro dejan de valer si cambió la cantidad de pistas.
    int views = 0; for (auto &x : s.extraRoot) if (x.startsWith("<ScoreViews")) views = x.count("<ScoreView "); if (views && views != s.tracks.size() + 1) m.removeIf([](auto it) { return it.key().startsWith("Content/ScoreViews/") || it.key().startsWith("Content/Stylesheets/scoreview") || it.key() == "Content/LayoutConfiguration"; });
    QSaveFile f(path);  // escribe aparte y reemplaza al final: un corte no daña el original
    if (!f.open(QIODevice::WriteOnly)) throw FormatError{"No se pudo guardar: " + f.errorString()};
    f.write(zip(m)); if (!f.commit()) throw FormatError{"No se pudo guardar: " + f.errorString()};
}
