// Modelo de la partitura. Los contenedores Qt comparten memoria al copiarse
// (copy-on-write), así que guardar el Score completo para deshacer es barato.
#pragma once
#include <QByteArray>
#include <QColor>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

constexpr double PPQ = 960.0;  // ticks por negra

enum class Harm { None, Natural, Artificial, Pinch, Tap, Semi, Feedback };
enum SlideFlag { SlShift = 1, SlLegato = 2, SlOutDown = 4, SlOutUp = 8, SlInBelow = 16, SlInAbove = 32 };
enum AccentFlag { AcStaccato = 1, AcHeavy = 4, AcNormal = 8, AcTenuto = 16 };

// Curva de bend o palanca: valores en % de tono (100 = un tono), posiciones 0..100.
struct Curve {
    bool on = false;
    double origin = 0, middle = 0, dest = 0;
    double oOff = 0, mOff1 = 50, mOff2 = 50, dOff = 100;
    double at(double pos) const;  // valor en % de tono
    double peak() const { return qMax(origin, qMax(middle, dest)); }
    bool operator==(const Curve &) const = default;
};

struct Note {
    int string = -1;  // 0 = la más grave; -1 = instrumento sin cuerdas
    int fret = 0;
    int midi = -1;  // altura real cuando no hay cuerda
    int artic = 0;  // índice de articulación (percusión)
    bool tieOrigin = false, tieDest = false;
    bool dead = false, ghost = false, palmMute = false, letRing = false;
    bool hopoOrigin = false, hopoDest = false, lhTap = false, tapped = false, showString = false;
    int accent = 0, vibrato = 0, slide = 0;
    Harm harm = Harm::None;
    double hfret = 12;
    Curve bend;
    int trill = -1;  // altura MIDI de la segunda nota
    QString leftFinger, rightFinger, ornament;
    QString spell;  // alteración escrita en el archivo: "", "#", "b", "x", "bb"
    bool hasSpell = false;
    QStringList extra, extraProps;  // XML que todavía no interpretamos: se conserva al guardar
};

struct Beat {
    int dur = 4;  // 1 redonda .. 64 semifusa
    int dots = 0;
    int tn = 1, td = 1, sn = 1, sd = 1;  // tuplet primario y anidado
    QList<Note> notes;                   // vacío = silencio
    int dyn = 4;                         // 0 ppp .. 7 fff
    int grace = 0;                       // 1 antes del pulso, 2 sobre el pulso
    QString text, chord;
    Curve whammy;
    int brush = 0, arpeggio = 0, pick = 0;  // 1 abajo, 2 arriba
    int tremolo = 0;                        // 8, 16, 32
    int fade = 0;                           // 1 in, 2 out, 3 swell
    bool slap = false, pop = false, deadSlap = false;
    int wah = 0;      // 1 abierto, 2 cerrado
    int hairpin = 0;  // 1 crescendo, 2 decrescendo
    int barVibrato = 0;
    int barre = 0;  // traste de la cejilla de dedo; 0 = no hay
    bool halfBarre = false;
    int golpe = 0;  // 1 dedo, 2 pulgar
    QString rasgueado, ottavia;
    QStringList lyrics;
    QStringList extra, extraProps;
    bool rest() const { return notes.isEmpty(); }
    double ticks() const;
    const Note *noteOn(int string) const;
    int noteIndex(int string) const;
};

struct Voice {
    QList<Beat> beats;
};

struct Bar {
    QString clef = "G2", ottavia, simile;
    QList<Voice> voices = QList<Voice>(4);
    QStringList extra;
    bool empty() const;
};

struct Chord {
    QString name;
    int baseFret = 0;
    QList<int> frets;  // por cuerda, grave → aguda; -1 = no se toca (relativo a baseFret)
    QString raw;       // XML original del diagrama
};

struct Staff {
    QList<int> tuning;  // grave → aguda
    int capo = 0;
    QString tuningName;
    QMap<QString, Chord> chords;
    QList<Bar> bars;
    QStringList extraProps;
    bool stringed() const { return !tuning.isEmpty(); }
};

struct Articulation {
    QString name, element, elementType;
    int line = 0;
    QStringList heads;
    QList<int> in;
    int out = 38;
};

struct Fx {
    QString id;  // vacío = ranura libre
    bool on = true;
    QList<double> p;  // perillas, 0..1
    QString extra;    // XML que no interpretamos
    bool operator==(const Fx &) const = default;
};
struct Sound {
    QString path, name, role = "User", raw;
    int program = 25;
    QList<Fx> chain;
    QString bank;  // banco RSE elegido a mano; vacío = automático, «gm» = General MIDI
    QString key() const { return path + ";" + name + ";" + role; }
};
struct SoundChange { int bar = 0; double pos = 0; int sound = 0; };                                    // índice en Track::sounds
struct MixChange { int bar = 0; double pos = 0; bool pan = false; double value = .8; bool linear = false; };  // volumen o paneo
constexpr int kSlots = 6;  // efectos por sonido

struct Track {
    QString name = "Guitarra", shortName;
    QColor color = QColor(230, 120, 90);
    bool perc = false;
    double volume = 0.8, pan = 0.5;  // 0..1, al empezar la canción
    bool mute = false, solo = false, visible = true;
    int transpose = -12;  // semitonos: sonido = escrito + transpose
    bool showStd = true, showTab = true;
    QList<Staff> staves = QList<Staff>(1);
    QList<Articulation> artics;
    QList<Sound> sounds = QList<Sound>(1);  // siempre hay al menos uno
    int sound = 0;                          // el que suena al empezar
    QList<SoundChange> soundChanges;        // los siguientes, en orden
    QList<MixChange> mixChanges;
    bool rse = true;                        // usa la cadena de efectos
    QList<double> eq = QList<double>(9, .5);
    bool eqOn = false;
    // Interpretación
    QString style = "Default";  // StringedPick, StringedFinger, StringedFingerPicking, BassSlap
    double palmMute = .3, accentuation = 0;
    bool autoBrush = false, autoLetRing = false, stringed = true;
    int program() const { return sounds[qBound(0, sound, int(sounds.size()) - 1)].program; }
    int soundAt(int bar, double pos) const;
    double mixAt(int bar, double pos, bool pan) const;  // sin contar la rampa
    void setMix(int bar, double pos, bool pan, double v);   // cambia el valor vigente en ese punto
    void addMix(MixChange c), setSoundAt(int bar, double pos, int i), removeSound(int i);
    QString freeName(const QString &base, int except = -1) const;  // nombre de sonido que no se repite
    void normalize();                                   // ordena los cambios y pasa los del inicio a los valores iniciales
    QStringList lyrics;
    QStringList stripParams, stripExtra;
    QStringList extra;
    QString rawInstrumentSet;
};

struct Fermata { QString type = "Medium"; int num = 0, den = 1; double length = .5; bool operator==(const Fermata &) const = default; };  // posición en redondas
struct MasterBar {
    int num = 4, den = 4;
    int key = 0;  // cantidad de sostenidos (+) o bemoles (−)
    bool minor = false;
    bool repeatStart = false;
    int repeatEnd = 0;  // veces en total; 0 = no hay
    int endings = 0;    // máscara de bits
    QString sectionLetter, section;
    bool hasSection = false;
    QString triplet = "NoTripletFeel";
    bool doubleBar = false, freeTime = false;
    QStringList targets, jumps;
    QList<Fermata> fermatas;
    QStringList extra;
    double ticks() const { return PPQ * 4 * num / den; }
};

struct Tempo {
    int bar = 0;
    double pos = 0;  // fracción del compás
    double bpm = 120;
    int unit = 2;  // 1 corchea, 2 negra, 3 negra con punto, 4 blanca, 5 blanca con punto
    bool linear = false, visible = true;
    QString text;
    double quarters() const;
};

struct SyncPoint { int bar = 0, occ = 0; double pos = 0, tempo = 120; qint64 frame = 0; };  // cuadros a 44.100 Hz
struct AudioTrack {
    bool present = false, enabled = true, mute = false, solo = false;
    QString name = "Pista de audio", shortName = "a.track", color = "150 110 220", original, hash, file;  // file: clave en Score::files
    double volume = .8, pan = .5;
    int semitones = 0, cents = 0, filter = 6, zoom = 396;
    qint64 padding = 0;
    QStringList strip;
    QList<SyncPoint> sync;
};

struct Score {
    QString title, subtitle, artist, album, words, music, wordsMusic, copyright, tabber, instructions, notices;
    QList<MasterBar> bars;
    QList<Track> tracks;
    QList<Tempo> tempos;
    bool anacrusis = false;
    AudioTrack audio;
    QList<Fx> master;  // dinámica, reverb, ecualizador y volumen; vacío = sin procesar
    QString masterExtra;
    // Secciones del GPIF que se devuelven intactas al guardar.
    QStringList extraScore, extraMaster, extraRoot, extraAutomations;
    QMap<QString, QByteArray> files;

    double barTicks(int bar) const;
    double tempoAt(int bar) const;
};

struct BeatRef {
    int track = 0, staff = 0, bar = 0, voice = 0, beat = 0;
    bool operator==(const BeatRef &) const = default;
};

namespace theory {
int sounding(const Track &, const Staff &, const Note &);  // MIDI real, con cejilla y armónicos aparte
double harmonicOffset(double hfret);                       // semitonos sobre la cuerda al aire
QString noteName(int midi, bool flats = false);
struct Spelled { int step; int alt; };  // step: diatónico absoluto (C0 = 0); alt: -2..2
Spelled spell(int midi, int key, const Note *n = nullptr);
int keyAlt(int stepInOctave, int key);
QString gmName(int program);
QString tuningName(const QList<int> &);
QString chordName(QList<int> midis);
}

QList<Articulation> defaultDrumKit();
int articulationFor(Track &, int midi);  // registra si falta
Sound gmSound(int program, bool perc = false);  // con los nombres de fábrica que se conocen
QString soundPatch(const Sound &);              // banco de Guitar Pro que le corresponde, si se conoce
Track makeTrack(const QString &kind, int bars, const Score &);
Score makeScore();
