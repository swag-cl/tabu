// Lo que cambia entre Linux y Windows: programas auxiliares, rutas de los bancos y salidas de audio.
#pragma once
#include <QByteArrayList>
#include <QStringList>
QString toolPath(const QString &name);             // junto a la aplicación o en el PATH; vacío si no está
QString toolMissing(const QString &name);          // qué hacer si falta
QStringList gmSoundfonts();                        // bancos General MIDI posibles, en orden
QByteArrayList nativePaths(const QString &file);   // formas de pasarle la ruta a una biblioteca en C
QList<const char *> audioDrivers();
