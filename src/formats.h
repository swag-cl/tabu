#pragma once
#include "model.h"
struct FormatError { QString what; };
Score loadScore(const QString &path);                     // detecta el formato; lanza FormatError
void saveGp(const Score &, const QString &path);          // .gp (GP7/GP8)
void exportMidi(const Score &, const QString &path);
QString exportAscii(const Score &, int track);

using FileMap = QMap<QString, QByteArray>;
FileMap unzip(const QByteArray &);
QByteArray zip(const FileMap &);
FileMap readGpx(const QByteArray &);
Score parseGpif(const QByteArray &xml);
QByteArray writeGpif(const Score &);
Score parseGp345(const QByteArray &);
QList<Fx> chainOf(const QString &soundXml);
void renameSound(Sound &, const QString &name);  // también dentro del XML original
