#include "platform.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
QString toolPath(const QString &n) { const QString d = QCoreApplication::applicationDirPath(); if (const QString p = QStandardPaths::findExecutable(n, {d, d + "/herramientas"}); !p.isEmpty()) return p; return QStandardPaths::findExecutable(n); }
QString toolMissing(const QString &n) {
#ifdef Q_OS_WIN
    return QString("Falta %1.exe. Vuelve a instalar la aplicación para recuperarlo.").arg(n);
#else
    return QString("Falta %1. En Fedora: sudo dnf install %2").arg(n, n == "ffmpeg" ? "ffmpeg-free" : n);
#endif
}
QStringList gmSoundfonts() {
    QStringList l{qEnvironmentVariable("TABU_SOUNDFONT")}; for (const char *n : {"FluidR3_GM.sf2", "default.sf2", "default.sf3"}) l << QCoreApplication::applicationDirPath() + "/soundfonts/" + n;
    l << "/usr/share/soundfonts/default.sf2" << "/usr/share/soundfonts/FluidR3_GM.sf2" << "/usr/share/sounds/sf2/FluidR3_GM.sf2" << "/usr/share/soundfonts/default.sf3"; l.removeIf([](auto &f) { return f.isEmpty() || !QFile::exists(f); }); return l;
}
QByteArrayList nativePaths(const QString &f) {
#ifdef Q_OS_WIN
    const QString p = QDir::toNativeSeparators(f); QByteArrayList l{p.toUtf8()}; if (p.toLocal8Bit() != l[0]) l << p.toLocal8Bit();  // carpetas con tildes, según la versión de FluidSynth
    wchar_t s[MAX_PATH]; const DWORD n = GetShortPathNameW(reinterpret_cast<const wchar_t *>(p.utf16()), s, MAX_PATH); if (n && n < MAX_PATH) if (const auto q = QString::fromWCharArray(s, int(n)).toLocal8Bit(); !l.contains(q)) l << q; return l;
#else
    return {QFile::encodeName(f)};
#endif
}
QList<const char *> audioDrivers() {
#ifdef Q_OS_WIN
    return {"wasapi", "dsound"};  // sin waveout: FluidSynth puede quedarse esperando para siempre si no hay dónde sonar
#else
    return {"pipewire", "pulseaudio", "alsa"};
#endif
}
