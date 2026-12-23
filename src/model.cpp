#include "model.h"
#include "effects.h"
#include <QSet>
#include <cmath>

double Curve::at(double p) const {
    auto lerp = [](double a, double b, double t) { return a + (b - a) * qBound(0.0, t, 1.0); };
    if (p <= oOff) return origin;
    if (p <= mOff1) return mOff1 > oOff ? lerp(origin, middle, (p - oOff) / (mOff1 - oOff)) : middle;
    if (p <= mOff2) return middle;
    if (p <= dOff) return dOff > mOff2 ? lerp(middle, dest, (p - mOff2) / (dOff - mOff2)) : dest;
    return dest;
}

double Beat::ticks() const {
    if (grace) return 0;
    double t = PPQ * 4 / dur;
    t *= dots == 2 ? 1.75 : dots == 1 ? 1.5 : 1.0;
    return t * td / tn * sd / sn;
}
const Note *Beat::noteOn(int s) const {
    for (auto &n : notes) if (n.string == s) return &n;
    return nullptr;
}
int Beat::noteIndex(int s) const {
    for (int i = 0; i < notes.size(); ++i) if (notes[i].string == s) return i;
    return -1;
}
bool Bar::empty() const {
    for (auto &v : voices) for (auto &b : v.beats) if (!b.rest()) return false;
    return true;
}
double Tempo::quarters() const {
    static const double f[] = {1, .5, 1, 1.5, 2, 3};
    return bpm * f[qBound(0, unit, 5)];
}
double Score::barTicks(int b) const {
    if (b < 0 || b >= bars.size()) return PPQ * 4;
    double full = bars[b].ticks();
    if (!anacrusis || b != 0) return full;
    double m = 0;
    for (auto &t : tracks) for (auto &s : t.staves) if (b < s.bars.size())
        for (auto &v : s.bars[b].voices) { double x = 0; for (auto &be : v.beats) x += be.ticks(); m = qMax(m, x); }
    return m > 0 ? qMin(m, full) : full;
}
double Score::tempoAt(int bar) const {
    double q = 120;
    for (auto &t : tempos) if (t.bar <= bar) q = t.quarters();
    return q;
}

namespace theory {
double harmonicOffset(double h) {
    static const QList<QPair<double, double>> m = {{2.4, 36}, {2.7, 34}, {3.2, 31}, {4, 28}, {5, 24}, {5.8, 34}, {7, 19},
        {8.2, 36}, {9, 28}, {9.6, 34}, {12, 12}, {14.7, 34}, {16, 28}, {17, 36}, {19, 19}, {21.7, 34}, {24, 24}};
    double best = 12, d = 99;
    for (auto &p : m) if (std::abs(p.first - h) < d) { d = std::abs(p.first - h); best = p.second; }
    return best;
}
int sounding(const Track &t, const Staff &s, const Note &n) {
    if (t.perc) return n.artic < t.artics.size() && n.artic >= 0 ? t.artics[n.artic].out : 38;
    if (n.string < 0 || n.string >= s.tuning.size()) return n.midi >= 0 ? n.midi : 60;
    return s.tuning[n.string] + s.capo + n.fret;
}
QString noteName(int m, bool flats) {
    static const char *sh[] = {"C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"};
    static const char *fl[] = {"C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B"};
    int p = ((m % 12) + 12) % 12;
    return QString::fromUtf8(flats ? fl[p] : sh[p]);
}
int keyAlt(int step, int key) {
    static const int sharps[] = {3, 0, 4, 1, 5, 2, 6}, flats[] = {6, 2, 5, 1, 4, 0, 3};
    for (int i = 0; i < qAbs(key) && i < 7; ++i) if ((key > 0 ? sharps[i] : flats[i]) == step) return key > 0 ? 1 : -1;
    return 0;
}
Spelled spell(int midi, int key, const Note *n) {
    static const int base[] = {0, 2, 4, 5, 7, 9, 11};
    int pc = ((midi % 12) + 12) % 12, bestStep = 0, bestAlt = 0, bestCost = 99;
    int want = 99;
    if (n && n->hasSpell) want = n->spell == "#" ? 1 : n->spell == "b" ? -1 : n->spell == "x" ? 2 : n->spell == "bb" ? -2 : 0;
    for (int s = 0; s < 7; ++s) for (int a = -2; a <= 2; ++a) {
        if (((base[s] + a) % 12 + 12) % 12 != pc) continue;
        int k = keyAlt(s, key);
        int cost = a == k ? 0 : a == 0 ? 1 : qAbs(a) == 2 ? 20 : ((key < 0) == (a < 0) ? 2 : 3);
        if (want != 99) cost = a == want ? -1 : cost + 10;
        if (cost < bestCost) { bestCost = cost; bestStep = s; bestAlt = a; }
    }
    int oct = (midi - bestAlt - base[bestStep]) / 12;
    return {oct * 7 + bestStep, bestAlt};
}
QString gmName(int p) {
    static const QStringList n = QString::fromUtf8(
        "Piano de cola|Piano brillante|Piano eléctrico de cola|Honky-tonk|Piano eléctrico 1|Piano eléctrico 2|Clavecín|Clavinet|"
        "Celesta|Glockenspiel|Caja de música|Vibráfono|Marimba|Xilófono|Campanas tubulares|Dulcémele|"
        "Órgano Hammond|Órgano percusivo|Órgano de rock|Órgano de iglesia|Armonio|Acordeón|Armónica|Bandoneón|"
        "Guitarra de nailon|Guitarra de acero|Guitarra jazz|Guitarra limpia|Guitarra con palm mute|Guitarra con overdrive|Guitarra con distorsión|Armónicos de guitarra|"
        "Contrabajo|Bajo con dedos|Bajo con púa|Bajo sin trastes|Bajo slap 1|Bajo slap 2|Bajo sintetizado 1|Bajo sintetizado 2|"
        "Violín|Viola|Violonchelo|Contrabajo de arco|Cuerdas en trémolo|Cuerdas en pizzicato|Arpa|Timbales|"
        "Conjunto de cuerdas 1|Conjunto de cuerdas 2|Cuerdas sintetizadas 1|Cuerdas sintetizadas 2|Coro aah|Voz ooh|Voz sintetizada|Golpe de orquesta|"
        "Trompeta|Trombón|Tuba|Trompeta con sordina|Corno francés|Sección de bronces|Bronces sintetizados 1|Bronces sintetizados 2|"
        "Saxo soprano|Saxo alto|Saxo tenor|Saxo barítono|Oboe|Corno inglés|Fagot|Clarinete|"
        "Flautín|Flauta|Flauta dulce|Flauta de pan|Botella soplada|Shakuhachi|Silbido|Ocarina|"
        "Lead cuadrada|Lead sierra|Lead calíope|Lead chiff|Lead charango|Lead voz|Lead quintas|Lead bajo|"
        "Pad new age|Pad cálido|Pad polysynth|Pad coro|Pad arco|Pad metálico|Pad halo|Pad barrido|"
        "FX lluvia|FX banda sonora|FX cristal|FX atmósfera|FX brillo|FX duendes|FX ecos|FX ciencia ficción|"
        "Sitar|Banjo|Shamisen|Koto|Kalimba|Gaita|Violín folk|Shanai|"
        "Campanilla|Agogó|Tambor metálico|Bloque de madera|Taiko|Tom melódico|Tambor sintetizado|Platillo invertido|"
        "Ruido de trastes|Respiración|Olas|Pájaros|Teléfono|Helicóptero|Aplausos|Disparo").split('|');
    return n.value(p, "?");
}
QString tuningName(const QList<int> &t) {
    static const QList<QPair<QList<int>, QString>> k = {
        {{40, 45, 50, 55, 59, 64}, "Estándar"}, {{39, 44, 49, 54, 58, 63}, "Medio tono abajo"},
        {{38, 43, 48, 53, 57, 62}, "Un tono abajo"}, {{38, 45, 50, 55, 59, 64}, "Drop D"},
        {{37, 44, 49, 54, 58, 63}, "Drop D♭"}, {{36, 43, 48, 53, 57, 62}, "Drop C"}, {{35, 42, 47, 52, 56, 61}, "Drop B"},
        {{38, 45, 50, 55, 57, 62}, "DADGAD"}, {{38, 43, 50, 55, 59, 62}, "Sol abierto"}, {{38, 45, 50, 54, 57, 62}, "Re abierto"},
        {{40, 47, 52, 56, 59, 64}, "Mi abierto"}, {{35, 40, 45, 50, 55, 59, 64}, "7 cuerdas estándar"},
        {{30, 35, 40, 45, 50, 55, 59, 64}, "8 cuerdas estándar"}, {{28, 33, 38, 43}, "Bajo estándar"},
        {{26, 33, 38, 43}, "Bajo drop D"}, {{23, 28, 33, 38, 43}, "Bajo 5 cuerdas"}, {{23, 28, 33, 38, 43, 48}, "Bajo 6 cuerdas"},
        {{67, 60, 64, 69}, "Ukelele"}, {{55, 62, 69, 76}, "Mandolina / violín"}, {{67, 50, 55, 59, 62}, "Banjo 5 cuerdas"}};
    for (auto &p : k) if (p.first == t) return p.second;
    QStringList s; for (int m : t) s << noteName(m); return s.join(' ');
}
QString chordName(QList<int> ms) {
    if (ms.size() < 2) return {};
    std::sort(ms.begin(), ms.end());
    int bass = ms[0] % 12; QSet<int> pcs; for (int m : ms) pcs << m % 12;
    static const QList<QPair<QList<int>, QString>> q = {{{0, 7}, "5"}, {{0, 4, 7}, ""}, {{0, 3, 7}, "m"}, {{0, 4, 7, 10}, "7"},
        {{0, 4, 7, 11}, "maj7"}, {{0, 3, 7, 10}, "m7"}, {{0, 3, 6}, "dim"}, {{0, 3, 6, 9}, "dim7"}, {{0, 3, 6, 10}, "m7♭5"}, {{0, 4, 8}, "aug"},
        {{0, 2, 7}, "sus2"}, {{0, 5, 7}, "sus4"}, {{0, 5, 7, 10}, "7sus4"}, {{0, 4, 7, 9}, "6"}, {{0, 3, 7, 9}, "m6"}, {{0, 2, 4, 7}, "add9"},
        {{0, 2, 3, 7}, "m(add9)"}, {{0, 2, 4, 7, 10}, "9"}, {{0, 2, 4, 7, 11}, "maj9"}, {{0, 2, 3, 7, 10}, "m9"}, {{0, 3, 4, 7, 10}, "7♯9"},
        {{0, 4, 10}, "7"}, {{0, 4, 11}, "maj7"}, {{0, 3, 10}, "m7"}, {{0, 3, 7, 11}, "m(maj7)"}};
    for (int i = 0; i < 12; ++i) {
        int root = (bass + i) % 12; if (!pcs.contains(root)) continue;
        for (auto &c : q) { QSet<int> w; for (int x : c.first) w << (root + x) % 12;
            if (w == pcs) return noteName(root) + c.second + (root != bass ? "/" + noteName(bass) : QString()); }
    }
    return {};
}
}  // namespace theory

QList<Articulation> defaultDrumKit() {
    const QStringList n{"noteheadBlack", "noteheadHalf", "noteheadWhole"}, x{"noteheadXBlack", "noteheadXBlack", "noteheadXBlack"},
        c{"noteheadCircleX", "noteheadCircleX", "noteheadCircleX"}, d{"noteheadDiamondWhite", "noteheadDiamondWhite", "noteheadDiamondWhite"};
    return {{"Caja", "Snare", "snare", 3, n, {38}, 38}, {"Caja (aro)", "Snare", "snare", 3, x, {37}, 37}, {"Caja (rim shot)", "Snare", "snare", 3, d, {91}, 38},
        {"Hi-hat cerrado", "Charley", "hiHat", -1, x, {42}, 42}, {"Hi-hat semiabierto", "Charley", "hiHat", -1, {"noteheadCircleSlash", "noteheadCircleSlash", "noteheadCircleSlash"}, {92}, 46},
        {"Hi-hat abierto", "Charley", "hiHat", -1, c, {46}, 46}, {"Hi-hat con pedal", "Charley", "hiHat", 9, x, {44}, 44},
        {"Bombo acústico", "Acoustic Kick Drum", "kickDrum", 8, n, {35}, 35}, {"Bombo", "Kick Drum", "kickDrum", 7, n, {36}, 36},
        {"Tom muy agudo", "Tom Very High", "tom", 1, n, {50}, 50}, {"Tom agudo", "Tom High", "tom", 2, n, {48}, 48}, {"Tom medio", "Tom Medium", "tom", 4, n, {47}, 47},
        {"Tom grave", "Tom Low", "tom", 5, n, {45}, 45}, {"Tom muy grave", "Tom Very Low", "tom", 6, n, {43}, 43}, {"Tom de piso", "Tom Floor", "tom", 5, n, {41}, 41},
        {"Ride", "Ride", "ride", 0, x, {51}, 51}, {"Ride (borde)", "Ride", "ride", 0, x, {93}, 51}, {"Ride (campana)", "Ride", "ride", 0, d, {53, 127}, 53}, {"Ride 2", "Ride 2", "ride", 0, x, {59}, 59},
        {"Crash agudo", "Crash High", "crash", -2, x, {49}, 49}, {"Crash medio", "Crash Medium", "crash", -1, x, {57}, 57}, {"Splash", "Splash", "splash", -2, x, {55}, 55}, {"China", "China", "china", -3, x, {52}, 52},
        {"Cencerro", "Cowbell Medium", "cowbell", 0, {"noteheadTriangleUpBlack", "noteheadTriangleUpHalf", "noteheadTriangleUpWhole"}, {56, 99, 100, 102, 103}, 56},
        {"Palmas", "Hand Clap", "handClap", 3, x, {39}, 39}, {"Caja electrónica", "Electric Snare", "snare", 3, n, {40}, 40}, {"Pandereta", "Tambourine", "tambourine", 3, x, {54}, 54}};
}
int articulationFor(Track &t, int midi) {
    for (int i = 0; i < t.artics.size(); ++i) if (t.artics[i].in.contains(midi)) return i;
    for (auto &a : defaultDrumKit()) if (a.in.contains(midi)) { t.artics << a; t.rawInstrumentSet.clear(); return t.artics.size() - 1; }
    t.artics << Articulation{QString("Percusión %1").arg(midi), QString("Percussion %1").arg(midi), "percussion", 3, {"noteheadBlack", "noteheadHalf", "noteheadWhole"}, {midi}, qBound(0, midi, 127)};
    t.rawInstrumentSet.clear();
    return t.artics.size() - 1;
}

int Track::soundAt(int bar, double pos) const { int r = sound; for (auto &c : soundChanges) if (c.bar < bar || (c.bar == bar && c.pos <= pos + 1e-4)) r = c.sound; return qBound(0, r, int(sounds.size()) - 1); }
double Track::mixAt(int bar, double pos, bool pn) const { double r = pn ? pan : volume; for (auto &c : mixChanges) if (c.pan == pn && (c.bar < bar || (c.bar == bar && c.pos <= pos + 1e-4))) r = c.value; return r; }
void Track::setMix(int bar, double pos, bool pn, double v) { int k = -1; for (int i = 0; i < mixChanges.size(); ++i) if (auto &c = mixChanges[i]; c.pan == pn && (c.bar < bar || (c.bar == bar && c.pos <= pos + 1e-4))) k = i; if (k >= 0) mixChanges[k].value = v; else (pn ? pan : volume) = v; }
void Track::addMix(MixChange c) { mixChanges.removeIf([&](auto &x) { return x.pan == c.pan && x.bar == c.bar && std::abs(x.pos - c.pos) < 1e-4; }); mixChanges << c; normalize(); }
void Track::setSoundAt(int bar, double pos, int i) { soundChanges.removeIf([&](auto &x) { return x.bar == bar && std::abs(x.pos - pos) < 1e-4; }); soundChanges << SoundChange{bar, pos, i}; normalize(); int cur = sound; for (int k = 0; k < soundChanges.size();) if (soundChanges[k].sound == cur) soundChanges.removeAt(k); else cur = soundChanges[k++].sound; }
void Track::removeSound(int i) { if (sounds.size() < 2 || i < 0 || i >= sounds.size()) return; sounds.removeAt(i); auto fix = [&](int &x) { if (x > i) --x; else if (x == i) x = 0; }; fix(sound); for (auto &c : soundChanges) fix(c.sound); int cur = sound; for (int k = 0; k < soundChanges.size();) if (soundChanges[k].sound == cur) soundChanges.removeAt(k); else cur = soundChanges[k++].sound; }
QString Track::freeName(const QString &base, int except) const { QString n = base; for (int k = 2;; ++k) { bool used = false; for (int i = 0; i < sounds.size(); ++i) used |= i != except && sounds[i].name == n; if (!used) return n; n = QString("%1 %2").arg(base).arg(k); } }
void Track::normalize() {
    if (sounds.isEmpty()) sounds << Sound{}; const int n = sounds.size(); auto order = [](auto &a, auto &b) { return a.bar != b.bar ? a.bar < b.bar : a.pos < b.pos; };
    std::stable_sort(soundChanges.begin(), soundChanges.end(), order); std::stable_sort(mixChanges.begin(), mixChanges.end(), order);
    while (!soundChanges.isEmpty() && !soundChanges[0].bar && soundChanges[0].pos <= 0) sound = soundChanges.takeFirst().sound; sound = qBound(0, sound, n - 1); for (auto &c : soundChanges) c.sound = qBound(0, c.sound, n - 1);
    for (int i = 0; i < mixChanges.size();) if (auto c = mixChanges[i]; !c.bar && c.pos <= 0 && !c.linear) { (c.pan ? pan : volume) = c.value; mixChanges.removeAt(i); } else ++i;
}
// Sonidos de fábrica observados en archivos de Guitar Pro 7 y 8.
struct Factory { int prog; const char *path, *name, *patch; };
static const QList<Factory> &factory() {
    static const QList<Factory> f{{0, "Orchestra/Keyboard/Acoustic Piano", "Acoustic Piano", "German-APiano"}, {24, "Stringed/Acoustic Guitars/Nylon Guitar", "Nylon", "Concerto-Nylon"}, {25, "Stringed/Acoustic Guitars/Steel Guitar", "Steel Mart", "D-Steel"},
        {26, "Stringed/Electric Guitars/Jazz Guitar", "Electric Guitar (jazz)", "ES-Guitar"}, {27, "Stringed/Electric Guitars/Clean Guitar", "Clean Strat", "Strat-Guitar"}, {29, "Stringed/Electric Guitars/Overdrive Guitar", "Overdrive", "Strat-Guitar"},
        {30, "Stringed/Electric Guitars/Distortion Guitar", "Distortion", "Classic-Guitar"}, {32, "Stringed/Basses/Acoustic Bass", "Acoustic Bass", "Acoustic-Bass"}, {33, "Stringed/Basses/Clean Bass", "Clean", "Pre-Bass"}, {36, "Stringed/Basses/Slap Bass", "Modern", "Modern-Bass"},
        {40, "Orchestra/Strings/Violin", "Solo", "Violin-Solo"}, {48, "Orchestra/Strings/Violin", "String Ensemble 1", "Violin1-Ensemble"}, {80, "Orchestra/Synth/Lead", "Lead 1 (square)", "Classic-Lead"}, {81, "Orchestra/Synth/Lead", "Lead 2 (sawtooth)", "Classic-Lead"},
        {-1, "Drums/Drums/Drumkit", "Drumkit", "Drumkit-Master"}, {-2, "Stringed/Other Stringed Instruments/Ukulele", "Ukulele", "CC-Ukulele"}};
    return f;
}
Sound gmSound(int pr, bool perc) { Sound s; s.program = perc ? 0 : qBound(0, pr, 127); for (auto &f : factory()) if (f.prog == (perc ? -1 : s.program)) { s.path = f.path; s.name = f.name; s.role = "Factory"; return s; } s.path = "Midi/" + QString::number(s.program); s.name = theory::gmName(s.program); return s; }
QString soundPatch(const Sound &s) { for (auto &f : factory()) if (s.path == f.path && s.program == qMax(0, f.prog)) return f.patch; for (auto &f : factory()) if (s.path == f.path) return f.patch; return {}; }

Track makeTrack(const QString &kind, int bars, const Score &s) {
    static const QList<QColor> cols = {{232, 122, 93}, {240, 196, 90}, {111, 192, 118}, {92, 188, 214}, {150, 128, 232}, {222, 120, 178}};
    Track t; t.color = cols[s.tracks.size() % cols.size()];
    struct K { const char *id, *name, *sh; int prog; QList<int> tun; int tr; const char *clef; };
    static const QList<K> ks = {{"acustica", "Guitarra acústica", "g.ac.", 25, {40, 45, 50, 55, 59, 64}, -12, "G2"},
        {"nailon", "Guitarra clásica", "g.cl.", 24, {40, 45, 50, 55, 59, 64}, -12, "G2"}, {"limpia", "Guitarra eléctrica limpia", "g.el.", 27, {40, 45, 50, 55, 59, 64}, -12, "G2"},
        {"distorsion", "Guitarra con distorsión", "g.dist.", 30, {40, 45, 50, 55, 59, 64}, -12, "G2"}, {"siete", "Guitarra de 7 cuerdas", "g.7", 30, {35, 40, 45, 50, 55, 59, 64}, -12, "G2"},
        {"bajo", "Bajo", "bajo", 33, {28, 33, 38, 43}, -12, "F4"}, {"bajo5", "Bajo de 5 cuerdas", "bajo", 33, {23, 28, 33, 38, 43}, -12, "F4"},
        {"ukelele", "Ukelele", "uke.", 24, {67, 60, 64, 69}, 0, "G2"}, {"piano", "Piano", "pno.", 0, {}, 0, "G2"}, {"cuerdas", "Cuerdas", "crd.", 48, {}, 0, "G2"},
        {"voz", "Voz", "voz", 52, {}, 0, "G2"}, {"bateria", "Batería", "bat.", 0, {}, 0, "Neutral"}};
    const K *k = &ks[0]; for (auto &x : ks) if (kind == x.id) k = &x;
    t.name = QString::fromUtf8(k->name); t.shortName = k->sh; t.transpose = k->tr;
    t.perc = kind == "bateria"; if (t.perc) t.artics = defaultDrumKit();
    t.sounds = {gmSound(k->prog, t.perc)}; if (kind == "ukelele") { auto &u = t.sounds[0]; u.path = "Stringed/Other Stringed Instruments/Ukulele"; u.name = "Ukulele"; } t.sounds[0].chain = defaultChain(k->prog, t.perc);
    if (!k->tun.isEmpty()) { t.style = k->prog == 24 ? "StringedFinger" : k->prog >= 32 && k->prog < 40 ? "StringedFinger" : "StringedPick"; t.autoBrush = k->prog < 32; t.accentuation = .2; } else t.stringed = false;
    Staff &st = t.staves[0]; st.tuning = k->tun; t.showTab = st.stringed();
    Bar b; b.clef = k->clef; b.voices[0].beats << Beat{};
    st.bars = QList<Bar>(qMax(1, bars), b);
    return t;
}
Score makeScore() {
    Score s; s.bars << MasterBar{}; s.tempos << Tempo{}; s.title = QString(); return s;
}
