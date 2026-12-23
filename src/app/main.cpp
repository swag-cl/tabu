#include "mainwindow.h"
#include "../freebanks.h"
#include "../rse.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QTranslator>
#include <cstdio>
int main(int argc, char **argv) {
    QApplication app(argc, argv); QApplication::setApplicationName(APP_ID); QApplication::setApplicationDisplayName(APP_NAME); QApplication::setApplicationVersion(APP_VERSION); QApplication::setOrganizationName(APP_ID); QApplication::setDesktopFileName(APP_DESKTOP); QApplication::setWindowIcon(QIcon::fromTheme(APP_DESKTOP, QIcon(":/icons/app.svg")));
    const QString icons = app.palette().window().color().lightness() < 128 ? "tabu-dark" : "tabu"; QIcon::setFallbackThemeName(icons);  // para los escritorios sin iconos Breeze
#ifdef Q_OS_WIN
    QIcon::setThemeName(icons);
#endif
    QTranslator qt; for (const char *n : {"qtbase", "qt"}) if (qt.load(QLocale(), n, "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)) || qt.load(QLocale(), n, "_", QCoreApplication::applicationDirPath() + "/translations")) { app.installTranslator(&qt); break; }
    QCommandLineParser p; p.setApplicationDescription("Editor de tablaturas compatible con Guitar Pro"); p.addHelpOption(); p.addVersionOption(); QCommandLineOption c({"c", "convertir"}, "Convierte el archivo y sale. El formato depende de la extensión: gp, pdf, mid, wav, mp3, ogg, flac o txt.", "salida"); p.addOption(c); QCommandLineOption r("importar-rse", "Importa bancos RSE de Guitar Pro 5 (.exe o .fsb) y sale."); p.addOption(r); QCommandLineOption w("bajar-rse", "Baja los bancos RSE del servidor de Arobas Music, los importa y sale."); p.addOption(w); QCommandLineOption l("bajar-libres", "Baja los sonidos libres recomendados y sale. Con «todos» o los nombres de los bancos, baja esos."); p.addOption(l); p.addPositionalArgument("archivos", "Tablaturas que abrir", "[archivos…]"); p.process(app); const auto f = p.positionalArguments();
    if (p.isSet(c)) { QString e; if (f.size() != 1) { fprintf(stderr, "Indica un solo archivo de entrada.\n"); return 2; } if (!MainWindow::convert(f[0], p.value(c), &e)) { fprintf(stderr, "%s\n", qPrintable(e)); return 1; } return 0; }
    if (p.isSet(r) || p.isSet(w)) { QString e; const int n = p.isSet(w) ? rseDownload(&e) : rseImport(f, &e); for (auto &b : rseBanks()) if (rseSoundfont(b, &e).isEmpty()) break; if (!e.isEmpty()) fprintf(stderr, "%s\n", qPrintable(e)); printf("%d bancos importados\n", n); return e.isEmpty() && n ? 0 : 1; }
    if (p.isSet(l)) { int bad = 0; for (auto &b : freeBanks()) if (!b.installed() && (f.isEmpty() ? b.basic : f.contains("todos") || f.contains(b.id))) { QString e; printf("%s… ", qPrintable(b.name)); fflush(stdout); const bool ok = freeDownload(b, [](double) { return true; }, &e); bad += !ok; printf("%s\n", ok ? "listo" : qPrintable(e)); } return bad > 0; }
    MainWindow win; win.show(); for (auto &x : f) win.open(x); return app.exec();
}
