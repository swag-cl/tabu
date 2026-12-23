// Dispara acciones y teclas al azar, acepta los diálogos y comprueba que la partitura siempre quede coherente.
#include "app/mainwindow.h"
#include "app/scoreview.h"
#include "app/panels.h"
#include "app/pedalboard.h"
#include "volcado.h"
#include "formats.h"
#include "layout.h"
#include "playback.h"
#include <QAbstractButton>
#include <QApplication>
#include <QSettings>
#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QSlider>
#include <QToolButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
QByteArray dumpJson(const Score &);
static QString check(const Document &d) {
    auto &s = d.score(); for (auto &t : s.tracks) { if (t.sounds.isEmpty() || t.sound < 0 || t.sound >= t.sounds.size()) return "sonido inicial"; for (auto &q : t.soundChanges) if (q.sound < 0 || q.sound >= t.sounds.size() || q.bar < 0 || q.bar >= s.bars.size()) return "cambio de sonido"; for (auto &q : t.mixChanges) if (q.bar < 0 || q.bar >= s.bars.size() || q.value < 0 || q.value > 1) return "cambio de mezcla"; for (auto &q : t.sounds) if (q.chain.size() > kSlots) return "cadena muy larga"; if (t.eq.size() != 9) return "ecualizador"; for (auto &st : t.staves) { if (st.bars.size() != s.bars.size()) return "cantidad de compases"; for (auto &b : st.bars) { if (b.voices.size() < 4 || b.voices[0].beats.isEmpty()) return "voz vacía"; for (auto &v : b.voices) for (auto &be : v.beats) for (auto &n : be.notes) { if (st.stringed() && (n.string < 0 || n.string >= st.tuning.size())) return "cuerda fuera de rango"; if (t.perc && n.artic >= t.artics.size()) return "pieza fuera de rango"; } } } }
    if (d.cur.bar >= s.bars.size() || !d.beat() && d.cur.voice == 0) return "cursor"; return {};
}
int main(int c, char **v) { // azar semilla segundos archivo…
    QTemporaryDir cfg; qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8()); qputenv("XDG_DATA_HOME", cfg.path().toUtf8()); QApplication app(c, v); QApplication::setApplicationName(APP_ID "-prueba"); QRandomGenerator rnd(atoi(v[1])); QSettings().setValue("ventana", QByteArray()); QSettings().setValue("ver/instrumento", true); MainWindow w; w.engine().master = 0; w.resize(1400, 900); w.show(); if (auto *in = w.findChild<Inspector *>()) QObject::disconnect(in, &Inspector::soundsRequested, nullptr, nullptr); QStringList log; int dialogs = 0, bad = 0, rt = 0, n = 0;
    QTimer t; t.setInterval(5); QObject::connect(&t, &QTimer::timeout, [&] { if (auto *m = QApplication::activeModalWidget()) { ++dialogs; if (auto *bb = m->findChild<QDialogButtonBox *>()) { auto bs = bb->buttons(); bs[rnd.bounded(bs.size())]->click(); } else if (auto *q = qobject_cast<QDialog *>(m)) q->reject(); } else if (auto *p = qobject_cast<QDialog *>(QApplication::activePopupWidget())) p->reject(); }); t.start();
    const QSet<QString> skip{"nuevo", "abrir", "guardar", "guardar-como", "cerrar", "imprimir", "salir", "pantalla", "exportar-pdf", "exportar-png", "exportar-svg", "exportar-mid", "exportar-wav", "exportar-txt", "tocar", "tocar-inicio", "bajar-rse", "importar-rse", "sonidos-libres"}; QList<QAction *> as; for (auto *a : w.findChildren<QAction *>()) if (!a->objectName().isEmpty() && !skip.contains(a->objectName())) as << a;
    if (c > 3) for (int i = 3; i < c; ++i) w.open(v[i]); else w.newScore("banda"); auto *d = w.doc(); auto *s = w.view(); QElapsedTimer e; e.start(); QByteArray first = dumpJson(d->score());
    while (e.elapsed() < atoi(v[2]) * 1000 && bad < 3) { ++n; const int k = rnd.bounded(10); QString what; if (k < 4) { what = QString::number(rnd.bounded(10)); QTest::keyClick(s, what[0].toLatin1()); } else if (k < 7) { static const Qt::Key ks[] = {Qt::Key_Left, Qt::Key_Right, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down, Qt::Key_Return, Qt::Key_Delete}; const auto q = ks[rnd.bounded(7)]; const bool sh = rnd.bounded(5) == 0; what = QString("tecla %1 %2").arg(q).arg(sh); QTest::keyClick(s, q, sh ? Qt::ShiftModifier : Qt::NoModifier); } else { auto *a = as[rnd.bounded(as.size())]; what = a->objectName(); a->trigger(); }
        if (k == 9) if (auto *in = w.findChild<Inspector *>()) { const int m = rnd.bounded(6); auto pick = [&](auto l) { return l.isEmpty() ? nullptr : l[rnd.bounded(l.size())]; };
            if (m < 2) { if (auto *ce = pick(in->findChildren<ChainEditor *>())) { const auto &cat = fxCatalog(); const int i = rnd.bounded(ce->count()), q = rnd.bounded(4); what += QString(" + cadena %1.%2").arg(i).arg(q); if (q == 0 && !ce->fixed()) ce->put(i, cat[rnd.bounded(int(cat.size()))].id); else if (q == 1) ce->move(i, rnd.bounded(ce->count())); else if (q == 2) ce->toggle(i); else ce->remove(i); } }
            else if (m == 2) { if (auto *b = pick(in->findChildren<QToolButton *>()); b && b->isEnabled() && !b->menu()) { what += " + botón " + b->text() + b->toolTip(); b->click(); if (auto *pm = qobject_cast<QMenu *>(QApplication::activePopupWidget())) { auto l = pm->actions(); auto *x = l[rnd.bounded(l.size())]; if (!x->menu()) x->trigger(); pm->close(); } } }
            else if (m == 3) { if (auto *b = pick(in->findChildren<QCheckBox *>()); b && b->isEnabled()) { what += " + casilla " + b->text(); b->click(); } } else if (m == 4) { if (auto *b = pick(in->findChildren<QSlider *>())) { what += " + deslizador"; b->setValue(rnd.bounded(101)); } }
            else if (auto *b = pick(in->findChildren<QComboBox *>()); b && b->isEnabled() && b->count()) { what += " + lista"; b->setCurrentIndex(rnd.bounded(b->count())); emit b->activated(b->currentIndex()); } }
        log << what; if (log.size() > 12) log.removeFirst(); if (auto x = check(*d); !x.isEmpty()) { ++bad; printf("incoherente (%s) tras: %s\n", qPrintable(x), qPrintable(log.join(", "))); }
        if (n % 60 == 0) { QCoreApplication::processEvents(); QTemporaryDir t2; const QString f = t2.filePath("a.gp"); try { saveGp(d->score(), f); const Score r = loadScore(f); const auto a = dumpJson(d->score()), b = dumpJson(r); ++rt; if (a != b) { ++bad; int i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i; printf("ida y vuelta distinta: …%s | …%s\n  tras: %s\n", a.mid(qMax(0, i - 60), 130).constData(), b.mid(qMax(0, i - 60), 130).constData(), qPrintable(log.join(", "))); }
            else if (const auto x = full(d->score()), y = full(r); x != y) { ++bad; int i = 0; while (i < x.size() && i < y.size() && x[i] == y[i]) ++i; printf("campo distinto:\n  %s\n  %s\n  tras: %s\n", qPrintable(x.value(i)), qPrintable(y.value(i)), qPrintable(log.join(", "))); } } catch (const FormatError &x) { ++bad; printf("no reabre: %s\n", qPrintable(x.what)); } } }
    printf("semilla %s: %d acciones, %d diálogos, %d ciclos de guardar y abrir, %d problemas\n", v[1], n, dialogs, rt, bad); return bad > 0;
}
