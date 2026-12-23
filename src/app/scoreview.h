// Vista de la partitura: hoja, cursor, selección y cabezal de reproducción.
#pragma once
#include "../layout.h"
#include "document.h"
#include <QAbstractScrollArea>
#include <QPixmap>
class QToolButton;
class QVariantAnimation;

class ScoreView : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum Mode { Page, Vertical, Horizontal };
    explicit ScoreView(Document *d, QWidget *p = nullptr);
    Document *doc() const { return m_doc; }
    const Layout &layoutData() const { return m_l; }
    void setMode(Mode m), setMulti(bool), setDark(bool), setChords(bool), setZoom(double z);
    Mode mode() const { return m_mode; }
    bool multi() const { return m_multi; }
    double zoom() const { return m_zoom; }
    void setPlayhead(int bar, double tick, bool playing);
    void revealCursor();
signals:
    void zoomChanged();
    void seek(int bar, double tick);
    void digit(int);
    void typed(const QString &);
    void contextRequested(QPoint);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void scrollContentsBy(int, int) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void changeEvent(QEvent *) override;

private:
    void relayout(), bounds(), scrollTo(QPointF target, bool animate);
    QPointF origin() const;
    QPointF toScore(QPointF p) const { return (p - origin()) / m_zoom; }
    bool place(QPointF p, bool extend);
    Document *m_doc;
    Layout m_l;
    Mode m_mode = Page;
    bool m_multi = false, m_chords = true, m_dark = false, m_playing = false, m_follow = true, m_auto = false;
    double m_zoom = 1, m_tick = 0;
    int m_bar = -1, m_editBar = -1, m_track = -1, m_lastSystem = -1;
    QHash<int, QPixmap> m_cache;
    QToolButton *m_resume;
    QVariantAnimation *m_anim;
};
