// Bancos de instrumentos: los libres (freebanks.h) y los RSE de Guitar Pro 5 que aporte la persona, que se leen de sus .fsb y se arman como SoundFont.
// Los RSE no se incluyen ni se guardan dentro de las canciones.
#pragma once
#include "model.h"
enum RseArt { RseNormal, RsePalmMute, RseDead, RseHarmonic, RseHopo, RseArts };
struct RseBank {
    QString id, name, fsb;   // «027_1_002», «Les Paul Electric Guitar»
    bool drum = false; int program = 0; QList<int> also; QList<int> opens;  // nota al aire de cada cuerda, de la más aguda a la más grave; vacío si no distingue cuerdas
    QString sf2; double db = 0;                                              // bancos libres: archivo listo y ajuste de volumen
    bool has(int key) const;                                                 // baterías: si trae esa tecla
    int preset(int pitch, int art) const;                                    // pitch: afinación de la cuerda
    double trim() const;                                                     // iguala el volumen con el banco General MIDI
};
QString rseDir();                                      // TABU_RSE, o la carpeta de datos
const QList<RseBank> &rseBanks(bool reload = false);
const RseBank *rseFind(const QString &id);
const RseBank *rseFor(const Sound &, bool perc, const QString &style = {});  // el que debe sonar, o nullptr si toca General MIDI
QString rseSoundfont(const RseBank &, QString *err);   // arma el SoundFont la primera vez y después usa la copia
int rseDownload(QString *err);                         // los baja del servidor de Arobas Music y los importa
int rseImport(const QStringList &files, QString *err);  // instaladores .exe o bancos .fsb; devuelve cuántos quedaron
