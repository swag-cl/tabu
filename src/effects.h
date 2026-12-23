// Efectos: amplificadores, pedales, reverbs, ecualizadores y dinámica.
// Los parámetros van de 0 a 1 y en el mismo orden que en los archivos .gp.
#pragma once
#include "model.h"
#include <QColor>
#include <memory>
#include <vector>

enum class FxKind { None, Combo, CleanCombo, Vintage, Stack, BassStack, BassAural, Overdrive, Fuzz, Ensemble, Chorus, Flanger, Phaser, Tremolo, Vibrato, Rotary,
    Delay, TapeDelay, Spring, Hall, Theater, Studio, Ambience, Plate, Sustainer, Leveler, Dynamics, Eq7, BassEq7, Eq10, Eq15, Wah, AutoWah, Octaver, Volume };

struct FxParam { QString name; double def; enum Type { Knob, Switch, Band } type = Knob; };
struct FxDef {
    QString id, name, group;
    FxKind kind = FxKind::None;
    QColor color;
    QList<FxParam> params;
    bool own = false;  // no existe en Guitar Pro o no conocemos su identificador: se guarda aparte
    bool amp = false;
};
const QList<FxDef> &fxCatalog();
FxDef fxDef(const QString &id);         // los identificadores desconocidos se asocian al efecto más parecido
Fx makeFx(const QString &id);           // con sus valores iniciales
bool fxDirty(const QList<Fx> &);        // la cadena trae un ampli o pedal que distorsiona
struct FxPreset { QString name; QList<Fx> chain; };
const QList<FxPreset> &fxPresets();     // cadenas completas
QList<Fx> defaultChain(int program, bool perc);
struct EqPreset { QString name; QList<double> values; };
const QList<EqPreset> &eqPresets();     // ecualizador de pista: 9 valores

class FxUnit {
public:
    virtual ~FxUnit() = default;
    virtual void set(const QList<double> &) = 0;
    virtual void run(float *l, float *r, int n) = 0;  // n ≤ 64
    virtual void tempo(double) {}
};
std::unique_ptr<FxUnit> makeUnit(const Fx &);

class FxChain {
public:
    explicit FxChain(const QList<Fx> &c = {});
    bool matches(const QList<Fx> &) const;  // misma secuencia de efectos: basta con actualizar perillas
    void update(const QList<Fx> &);
    void run(float *l, float *r, int n);
    void tempo(double qpm);
    bool empty() const { return m_slots.empty(); }
private:
    struct Slot { QString id; bool on; QList<double> p; std::unique_ptr<FxUnit> u; };
    std::vector<Slot> m_slots;
    int m_quiet = 1 << 30;  // muestras seguidas en silencio: después de la cola se deja de procesar
};

// Ecualizador de pista: agudos, graves y tres medios, en el orden del archivo.
std::unique_ptr<FxUnit> makeTrackEq();
std::vector<double> trackEqCurve(const QList<double> &v, const std::vector<double> &hz);  // en dB, para dibujarla
std::unique_ptr<FxUnit> makeStyleTone(const QString &style);  // púa, dedos o slap; nulo si no cambia el timbre
std::unique_ptr<FxUnit> makeAudioFilter(int kind);  // 0..5; 6 = sin filtro
