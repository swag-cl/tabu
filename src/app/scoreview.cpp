#include "scoreview.h"
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <cmath>

ScoreView::ScoreView(Document *d, QWidget *p) : QAbstractScrollArea(p), m_doc(d) {
    d->setParent(this); setFrameShape(NoFrame); setFocusPolicy(Qt::StrongFocus); viewport()->setCursor(Qt::ArrowCursor);
    m_resume = new QToolButton(this); m_resume->setText(tr("Volver a la reproducción")); m_resume->setIcon(QIcon::fromTheme("go-jump")); m_resume->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); m_resume->setFocusPolicy(Qt::NoFocus); m_resume->hide();
    connect(m_resume, &QToolButton::clicked, this, [this] { m_follow = true; m_lastSystem = -1; m_resume->hide(); });
    m_anim = new QVariantAnimation(this); m_anim->setDuration(260); m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_auto = true; const QPointF q = v.toPointF(); horizontalScrollBar()->setValue(qRound(q.x())); verticalScrollBar()->setValue(qRound(q.y())); m_auto = false; });
    for (auto *b : {horizontalScrollBar(), verticalScrollBar()}) connect(b, &QScrollBar::actionTriggered, this, [this] { m_anim->stop(); if (m_playing) { m_follow = false; m_resume->show(); } });
    connect(d, &Document::changed, this, &ScoreView::relayout);
    connect(d, &Document::cursorMoved, this, [this] { if (m_doc->cur.bar != m_editBar || (m_doc->cur.track != m_track && !m_multi)) relayout(); viewport()->update(); if (!m_playing) revealCursor(); });
    relayout();
}
void ScoreView::setMode(Mode m) { m_mode = m; relayout(); revealCursor(); }
void ScoreView::setMulti(bool b) { m_multi = b; relayout(); revealCursor(); }
void ScoreView::setChords(bool b) { m_chords = b; relayout(); }
void ScoreView::setDark(bool b) { m_dark = b; m_cache.clear(); viewport()->update(); }
void ScoreView::setZoom(double z) {
    z = qBound(.3, z, 4.0); if (qFuzzyCompare(z, m_zoom)) return; const QPointF c = toScore(viewport()->rect().center()); m_zoom = z; m_cache.clear();
    if (m_mode == Vertical) relayout(); else bounds();
    const QPointF n = c * m_zoom + origin() - QPointF(viewport()->rect().center()); horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(n.x())); verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(n.y())); viewport()->update(); emit zoomChanged();
}
void ScoreView::relayout() {
    LayoutOptions o; m_editBar = m_doc->cur.bar; m_track = m_doc->cur.track; o.editingBar = m_editBar; o.chordsTop = m_chords;
    if (m_multi) { for (int i = 0; i < m_doc->score().tracks.size(); ++i) if (m_doc->score().tracks[i].visible || i == m_track) o.tracks << i; } else o.tracks << m_track;
    o.paged = m_mode == Page; o.horizontal = m_mode == Horizontal; if (m_mode == Vertical) { o.width = qMax(520.0, viewport()->width() / m_zoom - 24); o.margin = 40; }
    m_l = engrave(m_doc->score(), o); m_cache.clear(); bounds(); viewport()->update();
}
void ScoreView::bounds() {
    const QSizeF s = m_l.size * m_zoom + QSizeF(48, 48); const QSize v = viewport()->size();
    horizontalScrollBar()->setRange(0, qMax(0, int(s.width()) - v.width())); horizontalScrollBar()->setPageStep(v.width()); horizontalScrollBar()->setSingleStep(40);
    verticalScrollBar()->setRange(0, qMax(0, int(s.height()) - v.height())); verticalScrollBar()->setPageStep(v.height()); verticalScrollBar()->setSingleStep(40);
}
QPointF ScoreView::origin() const { const double w = m_l.size.width() * m_zoom; const double x = w + 48 < viewport()->width() ? (viewport()->width() - w) / 2 : 24 - horizontalScrollBar()->value(); return {std::round(x), 24.0 - verticalScrollBar()->value()}; }
void ScoreView::scrollContentsBy(int, int) { viewport()->update(); }
void ScoreView::resizeEvent(QResizeEvent *) { if (m_mode == Vertical) relayout(); else bounds(); m_resume->adjustSize(); m_resume->move((width() - m_resume->width()) / 2, 14); }
void ScoreView::changeEvent(QEvent *e) { if (e->type() == QEvent::PaletteChange) { m_cache.clear(); viewport()->update(); } QAbstractScrollArea::changeEvent(e); }
void ScoreView::scrollTo(QPointF t, bool animate) {
    const QPointF from(horizontalScrollBar()->value(), verticalScrollBar()->value()); t = {qBound(0.0, t.x(), double(horizontalScrollBar()->maximum())), qBound(0.0, t.y(), double(verticalScrollBar()->maximum()))}; if ((t - from).manhattanLength() < 1) return;
    m_anim->stop(); if (!animate || !isVisible()) { horizontalScrollBar()->setValue(qRound(t.x())); verticalScrollBar()->setValue(qRound(t.y())); return; } m_anim->setStartValue(from); m_anim->setEndValue(t); m_anim->start();
}
void ScoreView::revealCursor() {
    if (m_l.systems.isEmpty()) return; const int si = m_l.barSystem.value(m_doc->cur.bar); const auto &sy = m_l.systems[si]; auto *st = m_l.staffPos(si, m_doc->cur.track, m_doc->cur.staff); const double x = m_l.xAt(m_doc->cur.bar, m_doc->beat() ? m_doc->beatTick(m_doc->cur) : 0);
    double top = (sy.rect.height() * m_zoom > viewport()->height() * .8 && st ? st->top : sy.rect.top()) * m_zoom + 24, bot = (sy.rect.height() * m_zoom > viewport()->height() * .8 && st ? st->bottom : sy.rect.bottom()) * m_zoom + 24;
    double vx = horizontalScrollBar()->value(), vy = verticalScrollBar()->value(); const double px = x * m_zoom + 24; if (top - 20 < vy) vy = top - 40; else if (bot + 20 > vy + viewport()->height()) vy = bot + 40 - viewport()->height();
    if (px - 60 < vx) vx = px - 120; else if (px + 60 > vx + viewport()->width()) vx = px - viewport()->width() * .35; scrollTo({vx, vy}, true);
}
void ScoreView::setPlayhead(int bar, double tick, bool playing) {
    if (playing && !m_playing) { m_follow = true; m_lastSystem = -1; } if (!playing) { m_resume->hide(); m_follow = true; }
    m_playing = playing; m_bar = bar; m_tick = tick; viewport()->update(); if (!playing || bar < 0 || bar >= m_l.barSystem.size() || !m_follow) return;
    const int si = m_l.barSystem[bar];
    if (m_mode == Horizontal) { const double x = m_l.xAt(bar, tick) * m_zoom + 24 - viewport()->width() * .35; m_auto = true; horizontalScrollBar()->setValue(int(x)); m_auto = false; return; }
    if (si == m_lastSystem) return; m_lastSystem = si; const auto &r = m_l.systems[si].rect; const double top = r.top() * m_zoom + 24, bot = r.bottom() * m_zoom + 24, vy = verticalScrollBar()->value();
    if (top < vy + 10 || bot > vy + viewport()->height() * .75) scrollTo({double(horizontalScrollBar()->value()), top - viewport()->height() * .12}, true);
}
void ScoreView::paintEvent(QPaintEvent *) {
    QPainter p(viewport()); const QColor win = palette().color(QPalette::Window); const bool darkUi = win.lightness() < 128; p.fillRect(viewport()->rect(), darkUi ? win.darker(118) : win.darker(107)); p.setRenderHint(QPainter::Antialiasing);
    const QPointF o = origin(); InkSet ink = paperInks(m_dark); const QColor accent = palette().color(QPalette::Highlight); const QRectF vis(toScore({0, 0}), toScore(QPointF(viewport()->width(), viewport()->height()))); p.translate(o); p.scale(m_zoom, m_zoom);
    for (auto &pg : m_l.pages) if (pg.intersects(vis)) { for (int i = 4; i > 0; --i) p.fillRect(pg.adjusted(-i, -i + 2, i, i + 2), QColor(0, 0, 0, 10)); p.fillRect(pg, ink.paper); }
    paintItems(p, m_l.header, ink);
    for (int i = 0; i < m_l.systems.size(); ++i) {
        auto &s = m_l.systems[i]; const QRectF r = s.rect.adjusted(-50, -30, 50, 30); if (!r.intersects(vis)) { m_cache.remove(i); continue; }
        if (r.width() * m_zoom > 4000 || r.height() * m_zoom > 4000) { // sistema enorme: dibuja solo lo que se ve
            QList<Item> v; for (auto &it : s.items) { double a = it.x, b = it.kind == Item::Line ? it.x2 : it.x + (it.kind == Item::Rect ? it.x2 : 0); if (it.kind == Item::Path) { const QRectF br = it.path.boundingRect(); a = br.left(); b = br.right(); } if (qMax(a, b) > vis.left() - 200 && qMin(a, b) < vis.right() + 60) v << it; } paintItems(p, v, ink); continue; }
        auto &px = m_cache[i]; if (px.isNull()) { const double dpr = devicePixelRatioF(); px = QPixmap((r.size() * m_zoom * dpr).toSize() + QSize(1, 1)); px.setDevicePixelRatio(dpr); px.fill(Qt::transparent); QPainter q(&px); q.setRenderHint(QPainter::Antialiasing); q.scale(m_zoom, m_zoom); q.translate(-r.topLeft()); paintItems(q, s.items, ink); }
        p.save(); p.resetTransform(); p.drawPixmap(o + r.topLeft() * m_zoom, px); p.restore();
    }
    const auto &c = m_doc->cur; QColor soft = accent; soft.setAlpha(46);
    if (m_doc->selecting) for (auto &r : m_doc->targets()) if (auto *b = m_l.find(r)) if (auto *st = m_l.staffPos(b->system, r.track, r.staff)) { const double y1 = st->stdY >= 0 ? st->stdY - 14 : st->tabY - 10, y2 = st->tabY >= 0 ? st->tabY + (st->strings - 1) * 1.5 * m_l.sp + 10 : st->stdY + 4 * m_l.sp + 14; p.fillRect(QRectF(QPointF(b->x - 8, y1), QPointF(qMax(b->x + 8, b->end - 8), y2)), soft); }
    if (m_playing && m_bar >= 0 && m_bar < m_l.barSystem.size()) { const int si = m_l.barSystem[m_bar]; const double x = m_l.xAt(m_bar, m_tick); const auto &sv = m_l.systems[si].staves; if (!sv.isEmpty()) { const double y1 = (sv.first().stdY >= 0 ? sv.first().stdY : sv.first().tabY) - 16, y2 = (sv.last().tabY >= 0 ? sv.last().tabY + (sv.last().strings - 1) * 1.5 * m_l.sp : sv.last().stdY + 4 * m_l.sp) + 16; p.fillRect(QRectF(x - 1, y1, 2, y2 - y1), accent); QPainterPath tr; tr.moveTo(x - 6, y1 - 7); tr.lineTo(x + 6, y1 - 7); tr.lineTo(x, y1 + 1); tr.closeSubpath(); p.fillPath(tr, accent); } return; }
    const int si = m_l.barSystem.value(c.bar); if (auto *st = m_l.staffPos(si, c.track, c.staff)) {
        auto *b = m_l.find(c); const double x = b ? b->x : m_l.xAt(c.bar, 0); double y; const auto &t = m_doc->track();
        if (m_doc->staff().stringed() && st->tabY >= 0) y = st->tabY + (st->strings - 1 - m_doc->string) * 1.5 * m_l.sp; else { const double base = st->stdY >= 0 ? st->stdY : st->tabY; auto *n = m_doc->note(); y = base + m_l.sp * (t.perc ? t.artics.value(m_doc->artic).line * .5 : pitchY(t, m_doc->bar(), m_doc->staff().stringed() ? (n ? theory::sounding(t, m_doc->staff(), *n) : m_doc->staff().tuning.value(m_doc->string)) : m_doc->pitch, m_doc->master().key)); }
        p.setPen(QPen(accent, hasFocus() ? 1.8 : 1.1)); QColor f = accent; f.setAlpha(30); p.setBrush(f); p.drawRoundedRect(QRectF(x - 8.5, y - 6.5, 17, 13), 3.5, 3.5); }
}
bool ScoreView::place(QPointF pt, bool extend) {
    BeatRef r; int s; const QPointF q = toScore(pt); if (!m_l.hit(q, m_doc->cur.voice, r, s)) return false; const auto &t = m_doc->score().tracks[r.track]; const auto &st = t.staves[r.staff]; auto *b = m_l.find(r); auto *sp = b ? m_l.staffPos(b->system, r.track, r.staff) : nullptr; int pitch = m_doc->pitch, ar = m_doc->artic;
    if (s < 0 && sp && sp->stdY >= 0) { const double y = (q.y() - sp->stdY) / m_l.sp; const Beat *be = m_doc->beat(r); double bd = .6; if (t.perc) { double d0 = 1e9; for (int i = 0; i < t.artics.size(); ++i) { const double d = std::abs(t.artics[i].line * .5 - y); const bool has = be && std::any_of(be->notes.begin(), be->notes.end(), [&](auto &n) { return n.artic == i; }); if (d - (has ? .3 : 0) < d0) { d0 = d - (has ? .3 : 0); ar = i; } } } else if (st.stringed()) { if (be) for (auto &n : be->notes) if (const double d = std::abs(pitchY(t, st.bars[r.bar], theory::sounding(t, st, n), m_doc->score().bars[r.bar].key) - y); d < bd) { bd = d; s = n.string; } } else { pitch = pitchAt(t, st.bars[r.bar], y, m_doc->score().bars[r.bar].key); if (be) for (auto &n : be->notes) if (const double d = std::abs(pitchY(t, st.bars[r.bar], n.midi, m_doc->score().bars[r.bar].key) - y); d < bd) { bd = d; pitch = n.midi; } } }
    if (s >= 0) m_doc->string = s; m_doc->pitch = pitch; m_doc->setCursor(r, extend); if (t.perc) m_doc->setLine(m_doc->string, pitch, ar); return true;
}
void ScoreView::mousePressEvent(QMouseEvent *e) { setFocus(); if (e->button() == Qt::RightButton && m_doc->selecting) return; if (!place(e->position(), e->modifiers() & Qt::ShiftModifier)) { m_doc->clearSelection(); return; } emit seek(m_doc->cur.bar, m_doc->beat() ? m_doc->beatTick(m_doc->cur) : 0); }
void ScoreView::mouseMoveEvent(QMouseEvent *e) { if (!(e->buttons() & Qt::LeftButton)) return; BeatRef r; int s; if (m_l.hit(toScore(e->position()), m_doc->cur.voice, r, s) && !(r == m_doc->cur)) m_doc->setCursor(r, true); }
void ScoreView::mouseDoubleClickEvent(QMouseEvent *e) { if (!place(e->position(), false)) return; if (!m_doc->staff().stringed()) m_doc->toggleLine(); else m_doc->selectBars(m_doc->cur.bar, m_doc->cur.bar); }
void ScoreView::wheelEvent(QWheelEvent *e) {
    if (e->modifiers() & Qt::ControlModifier) { setZoom(m_zoom * std::pow(1.0015, e->angleDelta().y())); e->accept(); return; }
    m_anim->stop(); if (m_playing && m_follow) { m_follow = false; m_resume->show(); }
    if (m_mode == Horizontal && e->angleDelta().x() == 0) { horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (e->pixelDelta().y() ? e->pixelDelta().y() : e->angleDelta().y())); e->accept(); return; } QAbstractScrollArea::wheelEvent(e);
}
void ScoreView::contextMenuEvent(QContextMenuEvent *e) { emit contextRequested(e->globalPos()); }
void ScoreView::keyPressEvent(QKeyEvent *e) {
    const bool sh = e->modifiers() & Qt::ShiftModifier; const auto m = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (!m) switch (e->key()) {
        case Qt::Key_Left: m_doc->moveBeat(-1, sh); return; case Qt::Key_Right: m_doc->moveBeat(1, sh); return; case Qt::Key_Up: m_doc->moveLine(1); return; case Qt::Key_Down: m_doc->moveLine(-1); return;
        case Qt::Key_Return: case Qt::Key_Enter: if (m_doc->staff().stringed()) m_doc->moveBeat(1); else m_doc->toggleLine(); return; case Qt::Key_Escape: m_doc->clearSelection(); return;
        case Qt::Key_Home: m_doc->moveBar(-m_doc->cur.bar - 1, sh); return; case Qt::Key_End: m_doc->moveBar(1 << 20, sh); return; case Qt::Key_Tab: m_doc->moveBar(1); return; default: break; }
    const QString t = e->text(); if (t.size() == 1 && t[0] >= '0' && t[0] <= '9' && !m) { emit digit(t[0].digitValue()); return; } if (t.size() == 1 && t[0].isPrint() && !(e->modifiers() & Qt::ControlModifier)) { emit typed(t); return; } QAbstractScrollArea::keyPressEvent(e);
}
