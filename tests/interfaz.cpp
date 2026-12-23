// Maneja la ventana real con teclado y ratón, y comprueba la partitura resultante.
#include "app/mainwindow.h"
#include "app/panels.h"
#include "app/pedalboard.h"
#include "app/scoreview.h"
#include "formats.h"
#include "rse.h"
#include <QApplication>
#include <QSettings>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QScrollBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
static int fails = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++fails; printf("FALLA línea %d: %s\n", __LINE__, #x); } } while (0)
int main(int c, char **v) { // interfaz carpeta_corpus carpeta_salida
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QTemporaryDir cfg; qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8()); qputenv("XDG_DATA_HOME", cfg.path().toUtf8()); QApplication app(c, v); QIcon::setThemeSearchPaths({"/usr/share/icons", ":/icons"}); QIcon::setThemeName("breeze"); QApplication::setApplicationName(APP_ID "-prueba"); const QString in = v[1], out = v[2];
    QSettings().setValue("ventana", QByteArray()); QSettings().setValue("ver/instrumento", true); MainWindow w; w.engine().master = 0; w.resize(1600, 980); w.show(); QTest::qWait(150); w.grab().save(out + "/ui-inicio.png");
    w.newScore("distorsion"); auto *d = w.doc(); auto *s = w.view(); CHECK(d); auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(s, k, m); }; auto type = [&](const char *t) { for (; *t; ++t) QTest::keyClick(s, *t); };
    CHECK(d->string == 5); w.action("dur-8")->trigger(); type("5"); CHECK(d->beat()->notes.size() == 1 && d->note()->fret == 5 && d->beat()->dur == 8); key(Qt::Key_Right); type("12"); CHECK(d->note() && d->note()->fret == 12); CHECK(d->bar().voices[0].beats.size() == 2);
    type("h"); CHECK(d->note()->hopoOrigin); key(Qt::Key_Right); type("7"); CHECK(d->note()->hopoDest); type("p"); CHECK(d->note()->palmMute); type("p"); CHECK(!d->note()->palmMute); w.action("deshacer")->trigger(); CHECK(d->note()->palmMute); w.action("rehacer")->trigger(); CHECK(!d->note()->palmMute);
    key(Qt::Key_Right); type("l"); CHECK(d->note() && d->note()->tieDest && d->note()->fret == 7); key(Qt::Key_Right); key(Qt::Key_Down); type("3"); CHECK(d->string == 4 && d->note()->fret == 3); type("."); CHECK(d->beat()->dots == 1); type("."); type("+"); CHECK(d->beat()->dur == 16); type("-"); CHECK(d->beat()->dur == 8); type("v"); CHECK(d->note()->vibrato == 1); type("S"); CHECK(d->note()->slide == SlShift); type("s"); CHECK(d->note()->slide == SlLegato);
    for (int i = 0; i < 3; ++i) { key(Qt::Key_Right); type("2"); } CHECK(d->bar().voices[0].beats.size() == 8); key(Qt::Key_Right); CHECK(d->cur.bar == 1 && d->cur.beat == 0); d->selectBars(0, 0); w.action("copiar")->trigger(); d->setCursor({0, 0, 1, 0, 0}); w.action("pegar")->trigger(); CHECK(d->bar().voices[0].beats.size() == 8 && d->beat()->notes[0].fret == 5); CHECK(d->bar().voices[0].beats[3].notes[0].tieDest);
    const int n = d->score().bars.size(); w.action("compas-insertar")->trigger(); CHECK(d->score().bars.size() == n + 1 && d->staff().bars.size() == n + 1); w.action("compas-eliminar")->trigger(); CHECK(d->score().bars.size() == n); d->setCursor({0, 0, 0, 0, 0}); type("x"); CHECK(d->note() == nullptr || d->note()->dead); type("x"); key(Qt::Key_Delete); 
    d->setCursor({0, 0, 1, 0, 0}); d->string = 5; key(Qt::Key_Up, Qt::ShiftModifier); CHECK(d->note()->fret == 6); d->shift(-1); key(Qt::Key_Down, Qt::AltModifier); CHECK(d->string == 4 && d->note()->fret == 10); w.action("repetir-abrir")->trigger(); CHECK(d->master().repeatStart); w.action("repetir-cerrar")->trigger(); CHECK(d->master().repeatEnd == 2);
    // Ratón sobre la tablatura y el diapasón
    { d->setCursor({0, 0, 2, 0, 0}); auto *b = s->layoutData().find({0, 0, 1, 0, 2}); auto *sp = s->layoutData().staffPos(b->system, 0, 0); CHECK(b && sp); auto screen = [&](QPointF q) { return (q * s->zoom() + QPointF((s->viewport()->width() - s->layoutData().size.width() * s->zoom()) / 2, 24 - s->verticalScrollBar()->value())).toPoint(); }; QTest::mouseClick(s->viewport(), Qt::LeftButton, {}, screen({b->x, sp->tabY + 1.5 * s->layoutData().sp * 2})); CHECK(d->cur.bar == 1 && d->cur.beat == 2 && d->string == 3); }
    const int before = d->beat()->notes.size(); auto *ip = w.findChild<InstrumentPanel *>(); QTest::mouseClick(ip, Qt::LeftButton, {}, QPoint(ip->width() / 2, ip->height() / 2)); CHECK(d->beat()->notes.size() == before + 1);
    d->transpose(2, 1); d->transpose(-2, 1); d->addTrack("bateria"); CHECK(d->track().perc); type("36"); CHECK(d->beat()->notes.size() == 1 && d->track().artics[d->beat()->notes[0].artic].out == 36); d->addTrack("piano"); d->setLine(0, 60, 0); key(Qt::Key_Up); CHECK(d->pitch == 62); key(Qt::Key_Return); CHECK(d->beat()->notes.size() == 1 && d->beat()->notes[0].midi == 62); QTest::qWait(250); w.grab().save(out + "/ui-nueva.png");
    { QTemporaryDir t; const QString f = t.filePath("a.gp"); saveGp(d->score(), f); Score r = loadScore(f); CHECK(r.tracks.size() == 3 && r.bars.size() == d->score().bars.size()); CHECK(r.tracks[0].staves[0].bars[1].voices[0].beats.size() == 8); CHECK(r.tracks[2].staves[0].bars[d->cur.bar].voices[0].beats[d->cur.beat].notes.value(0).midi == 62); }
    // Sonidos, efectos, mezcla e interpretación
    { d->setCursor({0, 0, 1, 0, 0}); auto *in = w.findChild<Inspector *>(); in->showTrack(true); QTest::qWait(50); ChainEditor *ch = nullptr, *ma = nullptr; for (auto *e : in->findChildren<ChainEditor *>()) (e->fixed() ? ma : ch) = e; CHECK(ch && ma); CHECK(!d->track().sounds[0].chain.isEmpty() && ch->chain() == d->track().sounds[0].chain);
      ch->put(0, "T_Phaser"); const QString id = ch->chain()[0].id; CHECK(d->track().sounds[0].chain[0].id == id); const int un = d->score().tracks.size(); auto *k = ch->findChild<Knob *>(); CHECK(k); const double v0 = d->track().sounds[0].chain[0].p.value(0); QTest::keyClick(k, Qt::Key_PageDown); QTest::keyClick(k, Qt::Key_PageDown); CHECK(d->track().sounds[0].chain[0].p.value(0) != v0 || v0 == 0); d->undo(); CHECK(d->track().sounds[0].chain[0].p.value(0) == v0 && d->track().sounds[0].chain[0].id == id); d->redo(); CHECK(un == d->score().tracks.size()); ch->toggle(0); CHECK(!d->track().sounds[0].chain[0].on); ch->toggle(0); ch->move(0, 2); CHECK(d->track().sounds[0].chain.value(2).id == id);
      auto button = [&](const QString &t) { for (auto *b : in->findChildren<QToolButton *>()) if (b->text() == t || b->toolTip() == t) return b; return static_cast<QToolButton *>(nullptr); }; button("Agregar otro sonido")->click(); CHECK(d->track().sounds.size() == 2 && d->track().sounds[0].name != d->track().sounds[1].name); button("Usar desde aquí")->click(); CHECK(d->track().soundChanges.size() == 1 && d->track().soundAt(1, 0) == 1 && d->track().soundAt(0, 0) == 0); d->setCursor({0, 0, 0, 0, 0}); QTest::qWait(30); CHECK(in->findChild<QListWidget *>()->currentRow() == 0); d->setCursor({0, 0, 1, 0, 0}); QTest::qWait(30); CHECK(in->findChild<QListWidget *>()->currentRow() == 1);
      if (!rseBanks().isEmpty()) { QComboBox *bk = nullptr; for (auto *q : in->findChildren<QComboBox *>()) if (q->findData("gm") >= 0) bk = q; CHECK(bk && bk->isVisibleTo(&w) && bk->width() > 200); CHECK(bk && bk->currentIndex() == 0 && bk->currentText().contains("Les Paul")); if (bk) { const int i = bk->findData("027_1_001"); CHECK(i > 0); bk->setCurrentIndex(i); emit bk->activated(i); CHECK(d->track().sounds[1].bank == "027_1_001"); QTemporaryDir t; saveGp(d->score(), t.filePath("b.gp")); CHECK(loadScore(t.filePath("b.gp")).tracks[0].sounds[1].bank == "027_1_001"); } }
      in->findChild<QListWidget *>()->item(1)->setText("Solo"); CHECK(d->track().sounds[1].name == "Solo"); ma->toggle(1); CHECK(d->score().master.size() == 4 && d->score().master[1].on); auto *eq = in->findChild<EqEditor *>(); auto q = d->track().eq; q[0] = .8; emit eq->edited(q, true); CHECK(d->track().eqOn && d->track().eq[0] == .8);
      for (auto *c2 : in->findChildren<QCheckBox *>()) if (c2->text().startsWith("Rasguear")) { const bool was = d->track().autoBrush; c2->click(); CHECK(d->track().autoBrush != was); }
      d->string = 4; CHECK(d->note()); if (!d->note()) return 1;
      for (auto id2 : {"orn-Turn", "izq-I", "der-M", "golpe", "oct-8va"}) w.action(id2)->trigger(); CHECK(d->note()->ornament == "Turn" && d->note()->leftFinger == "I" && d->note()->rightFinger == "M" && d->beat()->golpe == 1 && d->bar().ottavia == "8va"); w.action("izq-I")->trigger(); CHECK(d->note()->leftFinger.isEmpty()); w.action("izq-A")->trigger();
      d->edit("mezcla", [](Score &s2) { s2.tracks[0].addMix({2, 0, false, .3, false}); }); CHECK(qAbs(d->track().mixAt(1, 0, false) - d->track().volume) < 1e-6 && qAbs(d->track().mixAt(3, 0, false) - .3) < 1e-6); QTest::qWait(250); for (auto *sa : in->findChildren<QScrollArea *>()) if (sa->isVisible()) CHECK(sa->widget()->minimumSizeHint().width() <= sa->viewport()->width()); w.grab().save(out + "/ui-efectos.png"); for (auto *sa : in->findChildren<QScrollArea *>()) if (sa->isVisible()) sa->verticalScrollBar()->setValue(sa->verticalScrollBar()->maximum()); QTest::qWait(50); w.grab().save(out + "/ui-interpretacion.png"); in->showSong(); QTest::qWait(50); for (auto *sa : in->findChildren<QScrollArea *>()) { CHECK(sa->widget()->minimumSizeHint().width() <= sa->viewport()->width() || !sa->isVisible()); if (sa->isVisible()) sa->verticalScrollBar()->setValue(sa->verticalScrollBar()->maximum()); } QTest::qWait(50); w.grab().save(out + "/ui-master.png"); in->showTrack(true); w.engine().stop(); }
    for (int i = 0; i < 60 && d->canUndo(); ++i) d->undo(); while (d->canUndo()) d->undo(); CHECK(d->score().tracks.size() == 1 && d->bar().voices[0].beats.size() == 1); CHECK(!d->modified());
    // Archivos reales y reproducción
    CHECK(w.open(in + "/guitarpro8__canon-audio-track.gp")); d = w.doc(); s = w.view(); QTest::qWait(300); d->setCursor({0, 0, 16, 0, 0}); QTest::qWait(500); w.grab().save(out + "/ui-canon.png"); CHECK(w.engine().audio());
    w.action("tocar")->trigger(); QTest::qWait(1500); const double t = w.engine().tick(), q = w.engine().performance()->qpm(t); CHECK(w.engine().playing()); const double from = w.engine().performance()->order[16].start; printf("avance: %.2f s de música en 1,5 s\n", (t - from) / PPQ * 60 / q); CHECK((t - from) / PPQ * 60 / q > 1.2 && (t - from) / PPQ * 60 / q < 1.8); w.grab().save(out + "/ui-tocando.png"); w.action("tocar")->trigger(); CHECK(!w.engine().playing());
    CHECK(w.open(in + "/conversion__full-song.gp")); w.action("multipista")->trigger(); QTest::qWait(400); w.grab().save(out + "/ui-multi.png"); w.action("v-horizontal")->trigger(); QTest::qWait(400); w.grab().save(out + "/ui-horizontal.png");
    printf("%d comprobaciones, %d fallas\n", checks, fails); return fails > 0;
}
