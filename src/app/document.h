// Un documento abierto: partitura, cursor, selección, historial y operaciones de edición.
#pragma once
#include "../audio.h"
#include <QElapsedTimer>
#include <QObject>
#include <functional>

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(Score s, QString path = {}, QObject *p = nullptr);

    const Score &score() const { return m_s; }
    const Track &track() const { return m_s.tracks[cur.track]; }
    const Staff &staff() const { return track().staves[cur.staff]; }
    const Bar &bar() const { return staff().bars[cur.bar]; }
    const MasterBar &master() const { return m_s.bars[cur.bar]; }
    const Beat *beat() const { return beat(cur); }
    const Beat *beat(const BeatRef &) const;
    const Note *note() const;  // la nota bajo el cursor
    QString title() const;

    std::shared_ptr<const Pcm> pcm;  // audio decodificado de la pista de audio
    QString path;       // vacío si todavía no se guarda
    bool native = false;  // true si es .gp y se puede sobrescribir
    bool modified() const { return m_rev != m_saved; }
    void markSaved() { m_saved = m_rev; emit changed(); }

    // Cursor y selección
    BeatRef cur, anchor;
    bool selecting = false;
    int string = 0, pitch = 60, artic = 0;
    void setCursor(BeatRef r, bool extend = false);
    void setLine(int string, int pitch, int artic);
    void clearSelection();
    void selectBars(int a, int b);
    void moveBeat(int d, bool extend = false);
    void moveBar(int d, bool extend = false);
    void moveLine(int d);
    void moveTrack(int d);
    QList<BeatRef> targets() const;  // selección, o el tiempo del cursor
    QPair<int, int> barRange() const;
    double beatTick(const BeatRef &) const;

    // Historial. Con la misma clave y seguidas, dos ediciones cuentan como una.
    void edit(const QString &label, const std::function<void(Score &)> &fn, const QString &key = {});
    void undo(), redo();
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString undoText() const { return canUndo() ? m_undo.last().label : QString(); }
    QString redoText() const { return canRedo() ? m_redo.last().label : QString(); }

    // Notas y tiempos
    using NoteGet = std::function<bool(const Note &)>;
    using NoteSet = std::function<void(Note &, bool)>;
    using BeatGet = std::function<bool(const Beat &)>;
    using BeatSet = std::function<void(Beat &, bool)>;
    bool allNotes(const NoteGet &) const;
    bool allBeats(const BeatGet &) const;
    void toggleNotes(const QString &label, const NoteGet &, const NoteSet &);
    void toggleBeats(const QString &label, const BeatGet &, const BeatSet &);
    void editNotes(const QString &label, const std::function<void(Note &)> &, const QString &key = {});
    void editBeats(const QString &label, const std::function<void(Beat &)> &, const QString &key = {});
    void typeDigit(int d);
    void toggleAt(int string, int fret, int midi, int artic);  // desde el diapasón, teclado o batería
    void toggleLine();                                         // pone o quita la nota de la línea actual
    void setDuration(int d);
    void stepDuration(int d);
    void tie(bool wholeBeat);
    void grace(int kind);
    void erase();
    void makeRest();
    void insertBeat();
    void deleteBeats();
    void shift(int semitones);
    void changeString(int d);
    void transpose(int semitones, int scope);  // 0 selección, 1 pista, 2 todas
    void moveToVoice(int v);
    void completeBars();

    // Compases y pistas
    void insertBars(int at, int n);
    void deleteBars();
    void editBars(const QString &label, const std::function<void(MasterBar &)> &);
    void addTrack(const QString &kind);
    void deleteTrack();
    void duplicateTrack();
    void shiftTrack(int d);
    void setTempo(int bar, double bpm, int unit, const QString &text, bool linear);

    void copy();
    void cut();
    void paste();
    static bool canPaste();
    int duration() const { return m_dur; }

signals:
    void changed();
    void cursorMoved();
    void mixChanged();
    void auditioned(int track, int key);  // para que suene la nota recién escrita

private:
    struct State { QString label; Score s; BeatRef cur; int string; quint64 rev; };
    Beat &input(Score &);  // tiempo del cursor, listo para recibir notas
    void clamp();
    void audition();
    Score m_s;
    QList<State> m_undo, m_redo;
    quint64 m_rev = 0, m_next = 0, m_saved = 0;
    QString m_key;
    QElapsedTimer m_clock;
    int m_dur = 8, m_digit = -1;
};

QList<Beat> restsFor(double ticks);
bool placeNote(const Track &, const Staff &, const Beat &, Note &, int midi);  // busca cuerda y traste para una altura
