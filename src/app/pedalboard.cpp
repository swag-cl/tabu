#include "pedalboard.h"
#include <QCheckBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

static QColor al(QColor c, int a) { c.setAlpha(a); return c; }

// ---------- Perilla ----------
Knob::Knob(FxParam d, QWidget *p) : QWidget(p), m_d(std::move(d)) { setFocusPolicy(Qt::StrongFocus); setFixedSize(sizeHint()); setCursor(m_d.type == FxParam::Switch ? Qt::PointingHandCursor : Qt::SizeVerCursor); setAccessibleName(m_d.name); }
void Knob::set(double v, const QString &t) { m_v = v; m_text = t; setToolTip(QString("%1: %2").arg(m_d.name, t)); setAccessibleDescription(t); update(); }
void Knob::change(double v) { v = qBound(0.0, v, 1.0); if (m_d.type == FxParam::Band && std::abs(v - .5) < .012) v = .5; if (v != m_v) { m_v = v; emit moved(v); update(); } }
void Knob::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const auto pal = palette(); const auto grp = isEnabled() ? QPalette::Normal : QPalette::Disabled; const QColor fg = pal.color(grp, QPalette::WindowText), ac = pal.color(grp, QPalette::Highlight); QFont f = font(); f.setPixelSize(10); p.setFont(f); const bool hot = m_drag || underMouse() || hasFocus();
    if (m_d.type == FxParam::Band) {
        const double t = 6, b = height() - 20, x = width() / 2.0, y = b - m_v * (b - t); p.setPen(QPen(al(fg, 40), 3, Qt::SolidLine, Qt::RoundCap)); p.drawLine(QPointF(x, t), QPointF(x, b)); p.setPen(QPen(ac, 3, Qt::SolidLine, Qt::RoundCap)); if (std::abs(m_v - .5) > .005) p.drawLine(QPointF(x, (t + b) / 2), QPointF(x, y)); p.setPen(QPen(hot ? ac : al(fg, 120), 1.2)); p.setBrush(pal.color(QPalette::Button)); p.drawRoundedRect(QRectF(x - 6, y - 4, 12, 8), 3, 3);
        QFont q = f; q.setPixelSize(8); p.setFont(q); p.setPen(al(fg, 190)); p.drawText(QRectF(-6, height() - 16, width() + 12, 14), Qt::AlignCenter, m_d.name); return;
    }
    const QPointF c(width() / 2.0, 22); if (m_d.type == FxParam::Switch) { const bool on = m_v > .5; const QRectF r(c.x() - 14, c.y() - 8, 28, 16); p.setPen(QPen(hot ? ac : al(fg, 70), 1)); p.setBrush(on ? ac : al(fg, 30)); p.drawRoundedRect(r, 8, 8); p.setPen(Qt::NoPen); p.setBrush(on ? pal.color(QPalette::HighlightedText) : al(fg, 200)); p.drawEllipse(QPointF(on ? r.right() - 8 : r.left() + 8, c.y()), 5.5, 5.5); }
    else {
        const QRectF arc(c.x() - 17, c.y() - 17, 34, 34); p.setPen(QPen(al(fg, 45), 3, Qt::SolidLine, Qt::RoundCap)); p.drawArc(arc, 225 * 16, -270 * 16); p.setPen(QPen(ac, 3, Qt::SolidLine, Qt::RoundCap)); if (m_v > .005) p.drawArc(arc, 225 * 16, int(-270 * 16 * m_v)); p.setPen(QPen(hot ? ac : al(fg, 60), 1)); p.setBrush(pal.color(QPalette::Button)); p.drawEllipse(c, 12, 12);
        const double a = (225 - 270 * m_v) * M_PI / 180; p.setPen(QPen(fg, 2, Qt::SolidLine, Qt::RoundCap)); p.drawLine(c + QPointF(std::cos(a) * 5, -std::sin(a) * 5), c + QPointF(std::cos(a) * 10, -std::sin(a) * 10));
    }
    p.setPen(al(fg, hot ? 255 : 190)); p.drawText(QRectF(0, height() - 18, width(), 14), Qt::AlignCenter, QFontMetrics(f).elidedText(hot && m_d.type == FxParam::Knob ? m_text : m_d.name, Qt::ElideRight, width()));
}
void Knob::mousePressEvent(QMouseEvent *e) { if (e->button() != Qt::LeftButton) return; if (m_d.type == FxParam::Switch) { change(m_v > .5 ? 0 : 1); return; } m_drag = true; m_at = e->position(); m_from = m_v; if (m_d.type == FxParam::Band) { change(1 - (e->position().y() - 6) / (height() - 26.0)); m_from = m_v; } update(); }
void Knob::mouseMoveEvent(QMouseEvent *e) { if (!m_drag) return; const QPointF d = e->position() - m_at; if (m_d.type == FxParam::Band) change(1 - (e->position().y() - 6) / (height() - 26.0)); else change(m_from + (d.x() - d.y()) / (e->modifiers() & Qt::ShiftModifier ? 800.0 : 160.0)); }
void Knob::mouseReleaseEvent(QMouseEvent *) { m_drag = false; update(); }
void Knob::mouseDoubleClickEvent(QMouseEvent *) { if (m_d.type != FxParam::Switch) change(m_d.def); m_drag = false; }
void Knob::wheelEvent(QWheelEvent *e) { if (!hasFocus()) { e->ignore(); return; } change(m_v + e->angleDelta().y() / 120.0 * .02); e->accept(); }  // sin foco, la rueda desplaza el panel
void Knob::keyPressEvent(QKeyEvent *e) {
    if (m_d.type == FxParam::Switch) { if (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return) change(m_v > .5 ? 0 : 1); else QWidget::keyPressEvent(e); return; }
    switch (e->key()) { case Qt::Key_Up: case Qt::Key_Right: change(m_v + .01); break; case Qt::Key_Down: case Qt::Key_Left: change(m_v - .01); break; case Qt::Key_PageUp: change(m_v + .1); break; case Qt::Key_PageDown: change(m_v - .1); break; case Qt::Key_Home: change(0); break; case Qt::Key_End: change(1); break; default: QWidget::keyPressEvent(e); }
}

// ---------- Ranuras ----------
class ChainStrip : public QWidget {
public:
    ChainEditor *e; int press = -1, over = -1; QPoint at; bool drag = false;
    explicit ChainStrip(ChainEditor *p) : QWidget(p), e(p) { setFixedHeight(46); setMouseTracking(true); setFocusPolicy(Qt::StrongFocus); setAccessibleName(QObject::tr("Cadena de efectos")); }
    QRectF tile(int i) const { const int n = e->count(); const double w = qMin(e->fixed() ? 76.0 : 40.0, (width() - 4.0 * (n - 1)) / n); return {i * (w + 4), 3, w, 40}; }
    int hit(QPointF q) const { for (int i = 0; i < e->count(); ++i) if (tile(i).adjusted(-2, 0, 2, 0).contains(q)) return i; return -1; }
    static void icon(QPainter &p, const FxDef &d, QPointF c) {
        p.setBrush(Qt::NoBrush); QPainterPath q; auto L = [&](double a, double b, double x, double y) { p.drawLine(c + QPointF(a, b), c + QPointF(x, y)); };
        if (d.amp) { p.drawRoundedRect(QRectF(c.x() - 9, c.y() - 8, 18, 16), 2, 2); L(-9, -3, 9, -3); for (int i = -1; i <= 1; ++i) p.drawEllipse(c + QPointF(i * 4.5, -5.5), .6, .6); p.drawEllipse(c + QPointF(0, 2.6), 3.4, 3.4); }
        else if (d.group == "Distorsión") { q.moveTo(c + QPointF(-9, 5)); for (auto z : {QPointF(-6, -6), QPointF(-1, -6), QPointF(1, 6), QPointF(6, 6), QPointF(9, -5)}) q.lineTo(c + z); p.drawPath(q); }
        else if (d.group == "Modulación") { q.moveTo(c + QPointF(-9, 0)); q.cubicTo(c + QPointF(-5, -12), c + QPointF(-4, 12), c); q.cubicTo(c + QPointF(4, -12), c + QPointF(5, 12), c + QPointF(9, 0)); p.drawPath(q); }
        else if (d.group == "Retardo y reverb") { for (int i = 0; i < 5; ++i) L(-8 + i * 4, 7, -8 + i * 4, 7 - 14 * std::pow(.68, i)); }
        else if (d.group == "Dinámica") { L(0, -9, 0, -3); L(-3, -6, 0, -3); L(3, -6, 0, -3); L(0, 9, 0, 3); L(-3, 6, 0, 3); L(3, 6, 0, 3); L(-8, 0, 8, 0); }
        else if (d.group == "Ecualización") { for (int i = -1; i <= 1; ++i) { L(i * 6, -8, i * 6, 8); p.drawEllipse(c + QPointF(i * 6, i == 0 ? 3 : -3), 2.2, 2.2); } }
        else { q.moveTo(c + QPointF(-9, 6)); q.cubicTo(c + QPointF(-3, 6), c + QPointF(-3, -7), c + QPointF(0, -7)); q.cubicTo(c + QPointF(3, -7), c + QPointF(3, 6), c + QPointF(9, 6)); p.drawPath(q); }
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const auto pal = palette(); const QColor fg = pal.color(QPalette::WindowText), ac = pal.color(QPalette::Highlight); const auto &ch = e->chain();
        for (int i = 0; i < e->count(); ++i) {
            const QRectF r = tile(i).adjusted(1, 1, -1, -1); const bool has = i < ch.size() && !ch[i].id.isEmpty(), cur = i == e->current();
            if (!has) { p.setPen(QPen(al(fg, i == over ? 160 : 70), 1.2, Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(r, 6, 6); p.setPen(QPen(al(fg, i == over ? 230 : 130), 1.6, Qt::SolidLine, Qt::RoundCap)); p.drawLine(r.center() - QPointF(5, 0), r.center() + QPointF(5, 0)); p.drawLine(r.center() - QPointF(0, 5), r.center() + QPointF(0, 5)); continue; }
            const auto d = fxDef(ch[i].id); QColor c = d.color; if (!ch[i].on) c = QColor::fromHsv(c.hue(), c.saturation() / 4, c.value(), 90); p.setPen(Qt::NoPen); p.setBrush(c); p.drawRoundedRect(r, 6, 6); const QColor ink = !ch[i].on ? al(fg, 150) : qGray(c.rgb()) > 150 ? QColor(25, 25, 28) : QColor(255, 255, 255); p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); icon(p, d, r.center());
            if (cur) { p.setPen(QPen(hasFocus() ? fg : ac, 2)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(tile(i).adjusted(0, 0, 0, 0), 7, 7); } else if (drag && i == over) { p.setPen(QPen(ac, 2, Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(tile(i), 7, 7); }
        }
    }
    void mousePressEvent(QMouseEvent *m) override { const int i = hit(m->position()); if (i < 0) return; const bool has = i < e->chain().size() && !e->chain()[i].id.isEmpty(); if (m->button() == Qt::RightButton || !has) { e->menuFor(i, mapToGlobal(tile(i).bottomLeft().toPoint())); return; } press = i; at = m->pos(); e->select(i); }
    void mouseMoveEvent(QMouseEvent *m) override {
        const int i = hit(m->position()); if (press >= 0 && !e->fixed() && (m->pos() - at).manhattanLength() > 8) { drag = true; setCursor(Qt::ClosedHandCursor); } if (i != over) { over = i; update(); }
        if (!drag) { const auto &c = e->chain(); setToolTip(i < 0 ? QString() : i < c.size() && !c[i].id.isEmpty() ? QObject::tr("%1%2\nDoble clic apaga o enciende, clic derecho cambia, arrastra para ordenar").arg(fxDef(c[i].id).name, c[i].on ? QString() : QObject::tr(" (apagado)")) : QObject::tr("Agregar un efecto")); }
    }
    void mouseReleaseEvent(QMouseEvent *) override { const int a = press, b = over; const bool d = drag; press = -1; drag = false; unsetCursor(); update(); if (d && a >= 0 && b >= 0 && a != b) e->move(a, b); }
    void mouseDoubleClickEvent(QMouseEvent *m) override { if (const int i = hit(m->position()); i >= 0) e->toggle(i); press = -1; }
    void leaveEvent(QEvent *) override { over = -1; update(); }
    void keyPressEvent(QKeyEvent *k) override { const int i = e->current(); switch (k->key()) { case Qt::Key_Left: if (k->modifiers() & Qt::AltModifier) e->move(i, i - 1); else e->select(i - 1); break; case Qt::Key_Right: if (k->modifiers() & Qt::AltModifier) e->move(i, i + 1); else e->select(i + 1); break; case Qt::Key_Return: case Qt::Key_Menu: e->menuFor(i, mapToGlobal(tile(i).bottomLeft().toPoint())); break; case Qt::Key_Space: e->toggle(i); break; case Qt::Key_Delete: e->remove(i); break; default: QWidget::keyPressEvent(k); } }
};

static QString valueText(const Fx &f, const FxDef &d, int i) {
    const double v = f.p.value(i, d.params[i].def); if (d.params[i].type == FxParam::Switch) return v > .5 ? QObject::tr("sí") : QObject::tr("no");
    if (d.params[i].type == FxParam::Band) { const bool pedal = d.kind == FxKind::Eq7 || d.kind == FxKind::BassEq7; const double g = (v - .5) * (pedal || f.p.value(1) > .5 ? 30 : 12); return QString("%1%2 dB").arg(g > 0.05 ? "+" : "").arg(g, 0, 'f', 1); }
    if ((d.kind == FxKind::Delay || d.kind == FxKind::TapeDelay) && i == 0) { static const char *n[] = {"1/16", "1/8 tres.", "1/8", "1/8 punt.", "1/4", "1/4 punt.", "1/2"}; if (f.p.value(3, 1) > .5) return n[qBound(0, int(v * 7), 6)]; return QString("%1 ms").arg(qRound(30 + v * 1170)); }
    return QString("%1 %").arg(qRound(v * 100));
}
ChainEditor::ChainEditor(QList<QStringList> g, QWidget *p) : QWidget(p), m_groups(std::move(g)) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(4); m_strip = new ChainStrip(this); v->addWidget(m_strip); auto *h = new QHBoxLayout; h->setSpacing(2); auto btn = [&](const QString &tip) { auto *b = new QToolButton; b->setAutoRaise(true); b->setToolTip(tip); h->addWidget(b); return b; };
    m_on = btn(tr("Encender o apagar")); m_on->setCheckable(true); m_on->setIcon(QIcon::fromTheme("system-shutdown-symbolic", QIcon::fromTheme("system-shutdown"))); if (m_on->icon().isNull()) m_on->setText("⏻"); m_name = btn(tr("Cambiar este efecto")); m_name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred); QFont f = font(); f.setWeight(QFont::DemiBold); m_name->setFont(f); m_del = btn(tr("Quitar de la cadena")); m_del->setIcon(QIcon::fromTheme("edit-delete-remove", QIcon::fromTheme("edit-delete"))); if (m_del->icon().isNull()) m_del->setText("×"); m_del->setVisible(!fixed()); v->addLayout(h);
    m_box = new QWidget; auto *gl = new QGridLayout(m_box); gl->setContentsMargins(0, 2, 0, 0); gl->setSpacing(2); v->addWidget(m_box);
    connect(m_on, &QToolButton::clicked, this, [this] { toggle(m_cur); }); connect(m_del, &QToolButton::clicked, this, [this] { remove(m_cur); }); connect(m_name, &QToolButton::clicked, this, [this] { menuFor(m_cur, m_name->mapToGlobal(QPoint(0, m_name->height()))); }); rebuild();
}
void ChainEditor::setChain(const QList<Fx> &c) { if (c == m_c && !m_shown.isNull()) return; m_c = c; if (m_cur >= count()) m_cur = 0; if (m_c.value(m_cur).id.isEmpty()) for (int i = 0; i < m_c.size(); ++i) if (!m_c[i].id.isEmpty()) { m_cur = i; break; } if (m_c.value(m_cur).id != m_shown) rebuild(); else values(); m_strip->update(); }
void ChainEditor::select(int i) { i = qBound(0, i, count() - 1); if (i == m_cur) return; m_cur = i; rebuild(); m_strip->update(); }
void ChainEditor::values() { const Fx f = m_c.value(m_cur); const auto d = fxDef(f.id); m_on->setChecked(f.on); for (int i = 0; i < m_knobs.size(); ++i) { m_knobs[i]->set(f.p.value(i, d.params[i].def), valueText(f, d, i)); m_knobs[i]->setEnabled(f.on); } }
void ChainEditor::rebuild() {
    for (auto *k : m_knobs) { k->hide(); k->deleteLater(); } m_knobs.clear(); const Fx f = m_c.value(m_cur); m_shown = f.id.isNull() ? QString("") : f.id; const bool has = !f.id.isEmpty(); m_on->setEnabled(has); m_del->setEnabled(has); m_name->setText(has ? fxDef(f.id).name : tr("Agregar un efecto")); auto *g = static_cast<QGridLayout *>(m_box->layout()); if (!has) { m_box->hide(); return; }
    delete g; g = new QGridLayout(m_box); g->setContentsMargins(0, 2, 0, 0); g->setSpacing(1); g->setAlignment(Qt::AlignLeft | Qt::AlignTop); const auto d = fxDef(f.id); int k = 0, row = 0; QWidget *bandBox = nullptr; QHBoxLayout *bl = nullptr; int bands = 0; for (auto &p : d.params) bands += p.type == FxParam::Band;
    for (int i = 0; i < d.params.size(); ++i) {
        auto *w = new Knob(d.params[i]); m_knobs << w; connect(w, &Knob::moved, this, [this, i, w](double v) { Fx &x = m_c[m_cur]; const auto def = fxDef(x.id); while (x.p.size() < def.params.size()) x.p << def.params[x.p.size()].def; x.p[i] = v; w->set(v, valueText(x, def, i)); if (def.params[i].type == FxParam::Switch) values(); emit edited(m_c, QString("perilla%1.%2").arg(m_cur).arg(i)); });
        if (d.params[i].type == FxParam::Band) { if (!bandBox) { if (k) { ++row; k = 0; } bandBox = new QWidget; bl = new QHBoxLayout(bandBox); bl->setContentsMargins(0, 0, 0, 0); bl->setSpacing(0); g->addWidget(bandBox, row++, 0, 1, 4); } w->setFixedWidth(bands > 10 ? 15 : bands > 8 ? 21 : 27); bl->addWidget(w); } else { g->addWidget(w, row, k); if (++k == 4) { k = 0; ++row; } }
    }
    if (bl) bl->addStretch(); m_box->show(); values();
}
void ChainEditor::put(int i, const QString &id) { i = qBound(0, i, count() - 1); while (m_c.size() <= i) m_c << Fx{}; m_c[i] = makeFx(id); m_cur = i; rebuild(); m_strip->update(); emit edited(m_c, {}); }
void ChainEditor::move(int a, int b) { if (fixed() || b < 0 || b >= count() || a < 0 || a >= m_c.size()) return; while (m_c.size() < count()) m_c << Fx{}; m_c.move(a, b); while (!m_c.isEmpty() && m_c.last().id.isEmpty()) m_c.removeLast(); m_cur = b; rebuild(); m_strip->update(); emit edited(m_c, {}); }
void ChainEditor::toggle(int i) { if (i >= m_c.size() || m_c[i].id.isEmpty()) return; m_c[i].on = !m_c[i].on; values(); m_strip->update(); emit edited(m_c, {}); }
void ChainEditor::remove(int i) { if (fixed() || i >= m_c.size() || m_c[i].id.isEmpty()) return; m_c.removeAt(i); while (!m_c.isEmpty() && m_c.last().id.isEmpty()) m_c.removeLast(); m_cur = qBound(0, i, qMax(0, int(m_c.size()) - 1)); rebuild(); m_strip->update(); emit edited(m_c, {}); }
void ChainEditor::menuFor(int i, QPoint at) {
    auto *m = new QMenu(this); m->setAttribute(Qt::WA_DeleteOnClose); m->setToolTipsVisible(true); const QString now = m_c.value(i).id; auto item = [&](QMenu *q, const FxDef &d) { auto *a = q->addAction(d.name); a->setCheckable(true); a->setChecked(d.id == now); if (d.own) a->setToolTip(tr("Guitar Pro abrirá el archivo sin este efecto")); connect(a, &QAction::triggered, this, [this, i, id = d.id] { put(i, id); }); };
    if (fixed()) { for (auto &d : fxCatalog()) if (m_groups[i].contains(d.id)) item(m, d); } else { QMap<QString, QMenu *> g; for (auto &d : fxCatalog()) { auto *&q = g[d.group]; if (!q) { q = m->addMenu(d.group); q->setToolTipsVisible(true); } item(q, d); } if (!now.isEmpty()) { m->addSeparator(); connect(m->addAction(m_c[i].on ? tr("Apagar") : tr("Encender")), &QAction::triggered, this, [this, i] { toggle(i); }); connect(m->addAction(tr("Quitar")), &QAction::triggered, this, [this, i] { remove(i); }); } }
    m->popup(at);
}
void ChainEditor::presets(QPoint at) { auto *m = new QMenu(this); m->setAttribute(Qt::WA_DeleteOnClose); auto set = [this](const QList<Fx> &c) { m_c = c; m_cur = 0; rebuild(); m_strip->update(); emit edited(m_c, {}); }; for (auto &p : fxPresets()) connect(m->addAction(p.name), &QAction::triggered, this, [set, c = p.chain] { set(c); }); m->addSeparator(); connect(m->addAction(tr("Sin efectos")), &QAction::triggered, this, [set] { set({}); }); m->popup(at); }

// ---------- Ecualizador ----------
class EqCurve : public QWidget {
public:
    EqEditor *e; int drag = -1, over = -1; static constexpr int gi[5] = {0, 1, 3, 6, 8}, fi[5] = {-1, 2, 4, 7, -1};
    explicit EqCurve(EqEditor *p) : QWidget(p), e(p) { setFixedHeight(120); setMinimumWidth(220); setMouseTracking(true); setToolTip(QObject::tr("Arrastra los puntos. La rueda sobre el del medio lo hace más ancho o más angosto.")); }
    double X(double hz) const { return std::log(hz / 30) / std::log(18000 / 30.0) * width(); } double Y(double db) const { return height() / 2.0 - db / 18 * (height() / 2.0 - 4); }
    static double hz(int i, double v) { return i == 0 ? 90 : i == 4 ? 9000 : i == 1 ? 80 * std::pow(1000 / 80.0, v) : i == 2 ? 300 * std::pow(20, v) : 1000 * std::pow(12, v); }
    QPointF point(int i) const { return {X(hz(i, fi[i] < 0 ? 0 : e->m_v[fi[i]])), Y((e->m_v[gi[i]] - .5) * 30)}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const auto pal = palette(); const QColor fg = pal.color(QPalette::Text), ac = pal.color(QPalette::Highlight); const bool on = e->m_on->isChecked(); p.setPen(Qt::NoPen); p.setBrush(pal.color(QPalette::Base)); p.drawRoundedRect(rect(), 5, 5); p.setPen(al(fg, 26)); for (double f : {100., 1000., 10000.}) p.drawLine(QPointF(X(f), 0), QPointF(X(f), height())); for (double d : {-12., 0., 12.}) p.drawLine(QPointF(0, Y(d)), QPointF(width(), Y(d)));
        QFont f = font(); f.setPixelSize(9); p.setFont(f); p.setPen(al(fg, 120)); p.drawText(QPointF(X(100) + 3, height() - 4), "100"); p.drawText(QPointF(X(1000) + 3, height() - 4), "1k"); p.drawText(QPointF(X(10000) + 3, height() - 4), "10k"); std::vector<double> hzs; for (int x = 0; x <= width(); x += 3) hzs.push_back(30 * std::pow(18000 / 30.0, double(x) / width())); const auto c = trackEqCurve(e->m_v, hzs); QPainterPath q; for (size_t i = 0; i < c.size(); ++i) { const QPointF z(i * 3.0, Y(qBound(-17.0, c[i], 17.0))); if (i) q.lineTo(z); else q.moveTo(z); } p.setPen(QPen(on ? ac : al(fg, 110), 2)); p.setBrush(Qt::NoBrush); p.drawPath(q);
        for (int i = 0; i < 5; ++i) { p.setPen(QPen(on ? ac : al(fg, 130), 1.6)); p.setBrush(i == drag || i == over ? (on ? ac : fg) : pal.color(QPalette::Base)); p.drawEllipse(point(i), 5, 5); }
    }
    int hit(QPointF q) const { int b = -1; double d = 14; for (int i = 0; i < 5; ++i) if (const double z = std::hypot(point(i).x() - q.x(), point(i).y() - q.y()); z < d) { d = z; b = i; } return b; }
    void mousePressEvent(QMouseEvent *m) override { drag = hit(m->position()); update(); }
    void mouseMoveEvent(QMouseEvent *m) override {
        if (drag < 0) { if (const int h = hit(m->position()); h != over) { over = h; update(); } return; } auto v = e->m_v; double g = .5 + (height() / 2.0 - m->position().y()) / (height() / 2.0 - 4) * 18 / 30; if (std::abs(g - .5) < .015) g = .5; v[gi[drag]] = qBound(0.0, g, 1.0);
        if (fi[drag] >= 0) { const double f = 30 * std::pow(18000 / 30.0, m->position().x() / width()), a = hz(drag, 0), b = hz(drag, 1); v[fi[drag]] = qBound(0.0, std::log(f / a) / std::log(b / a), 1.0); } e->m_v = v; if (!e->m_on->isChecked()) { QSignalBlocker b(e->m_on); e->m_on->setChecked(true); } update(); emit e->edited(v, true);
    }
    void mouseReleaseEvent(QMouseEvent *) override { drag = -1; update(); }
    void mouseDoubleClickEvent(QMouseEvent *m) override { if (const int i = hit(m->position()); i >= 0) { e->m_v[gi[i]] = .5; update(); emit e->edited(e->m_v, e->m_on->isChecked()); } }
    void wheelEvent(QWheelEvent *w) override { if (hit(w->position()) != 2) { w->ignore(); return; } e->m_v[5] = qBound(0.0, e->m_v[5] + w->angleDelta().y() / 120.0 * .05, 1.0); update(); emit e->edited(e->m_v, e->m_on->isChecked()); w->accept(); }
};
EqEditor::EqEditor(QWidget *p) : QWidget(p) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(4); auto *h = new QHBoxLayout; m_on = new QCheckBox(tr("Encendido")); h->addWidget(m_on); h->addStretch(); auto *b = new QToolButton; b->setText(tr("Ajustes")); b->setAutoRaise(true); b->setPopupMode(QToolButton::InstantPopup); h->addWidget(b); v->addLayout(h); m_curve = new EqCurve(this); v->addWidget(m_curve);
    auto *m = new QMenu(b); for (auto &x : eqPresets()) connect(m->addAction(x.name), &QAction::triggered, this, [this, q = x.values] { m_v = q; { QSignalBlocker s(m_on); m_on->setChecked(true); } m_curve->update(); emit edited(m_v, true); }); b->setMenu(m); connect(m_on, &QCheckBox::toggled, this, [this](bool o) { m_curve->update(); if (!m_busy) emit edited(m_v, o); });
}
void EqEditor::set(const QList<double> &v, bool on) { m_busy = true; m_v = v; while (m_v.size() < 9) m_v << .5; m_on->setChecked(on); m_busy = false; m_curve->update(); }
