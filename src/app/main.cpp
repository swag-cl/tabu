#include "mainwindow.h"
#include "../rse.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QTranslator>
#include <cstdio>
int main(int argc, char **argv) {
    QApplication app(argc, argv); QApplication::setApplicationName(APP_ID); QApplication::setApplicationDisplayName(APP_NAME); QApplication::setApplicationVersion(APP_VERSION); QApplication::setOrganizationName(APP_ID); QApplication::setDesktopFileName(APP_DESKTOP); QApplication::setWindowIcon(QIcon::fromTheme(APP_DESKTOP, QIcon(":/icons/app.svg")));
    QTranslator qt; if (qt.load(QLocale(), "qtbase", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&qt);
    QCommandLineParser p; p.setApplicationDescription("Editor de tablaturas compatible con Guitar Pro"); p.addHelpOption(); p.addVersionOption(); QCommandLineOption c({"c", "convertir"}, "Convierte el archivo y sale. El formato depende de la extensión: gp, pdf, mid, wav o txt.", "salida"); p.addOption(c); QCommandLineOption r("importar-rse", "Importa bancos RSE de Guitar Pro 5 (.exe o .fsb) y sale."); p.addOption(r); QCommandLineOption w("bajar-rse", "Baja los bancos RSE del servidor de Arobas Music, los importa y sale."); p.addOption(w); p.addPositionalArgument("archivos", "Tablaturas que abrir", "[archivos…]"); p.process(app); const auto f = p.positionalArguments();
    if (p.isSet(c)) { QString e; if (f.size() != 1) { fprintf(stderr, "Indica un solo archivo de entrada.\n"); return 2; } if (!MainWindow::convert(f[0], p.value(c), &e)) { fprintf(stderr, "%s\n", qPrintable(e)); return 1; } return 0; }
    if (p.isSet(r) || p.isSet(w)) { QString e; const int n = p.isSet(w) ? rseDownload(&e) : rseImport(f, &e); for (auto &b : rseBanks()) if (rseSoundfont(b, &e).isEmpty()) break; if (!e.isEmpty()) fprintf(stderr, "%s\n", qPrintable(e)); printf("%d bancos importados\n", n); return e.isEmpty() && n ? 0 : 1; }
    MainWindow win; win.show(); for (auto &x : f) win.open(x); return app.exec();
}
