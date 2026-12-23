// Bancos de sonido libres (FreePats) que se bajan del repositorio de Tabú. Los prepara tools/bancos.py.
#pragma once
#include <QList>
#include <QString>
#include <functional>
struct FreeBank {
    QString id, name, use, credit, license; int program; QList<int> also; double db;  // db iguala el volumen con General MIDI
    qint64 size, disk; const char *sha; bool basic;                                   // basic: viene marcado al ofrecer la descarga
    QString path() const; bool installed() const;
};
QString freeDir();  // TABU_LIBRES, o la carpeta de datos
const QList<FreeBank> &freeBanks();
const QList<int> &freeDrumKeys();  // teclas General MIDI que trae la batería libre; el resto suena con el banco general
bool freeDownload(const FreeBank &, const std::function<bool(double)> &progress, QString *err);  // progress devuelve false para cancelar
bool freeInstall(const FreeBank &, const QString &xz, QString *err);
