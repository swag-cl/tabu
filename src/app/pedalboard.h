// Pedalera: ranuras de efectos con sus perillas, y ecualizador de pista.
#pragma once
#include "../effects.h"
#include <QWidget>
class QToolButton; class QLabel; class QCheckBox;

class Knob : public QWidget {  // perilla, interruptor o banda de ecualizador
    Q_OBJECT
public:
    Knob(FxParam d, QWidget *p = nullptr);
    double value() const { return m_v; }
    void set(double v, const QString &text);
    QSize sizeHint() const override { return m_d.type == FxParam::Band ? QSize(22, 104) : QSize(61, 62); }
signals:
    void moved(double);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    void change(double v);
    FxParam m_d; QString m_text; double m_v = .5, m_from = .5; QPointF m_at; bool m_drag = false;
};

class ChainStrip;
class ChainEditor : public QWidget {
    Q_OBJECT
public:
    // groups vacío: cadena libre de kSlots ranuras. Con grupos: una ranura fija por grupo de identificadores.
    explicit ChainEditor(QList<QStringList> groups = {}, QWidget *p = nullptr);
    void setChain(const QList<Fx> &);
    const QList<Fx> &chain() const { return m_c; }
    int current() const { return m_cur; }
    void select(int i);
    void put(int i, const QString &id);  // pone un efecto en la ranura
    void move(int from, int to), toggle(int i), remove(int i);
    void menuFor(int i, QPoint at);
    int count() const { return m_groups.isEmpty() ? kSlots : int(m_groups.size()); }
    bool fixed() const { return !m_groups.isEmpty(); }
    void presets(QPoint at);
signals:
    void edited(const QList<Fx> &chain, const QString &key);  // key: para juntar en un solo paso los cambios de una perilla
private:
    void rebuild(), values();
    QList<QStringList> m_groups; QList<Fx> m_c; int m_cur = 0; QString m_shown;
    ChainStrip *m_strip; QToolButton *m_on, *m_name, *m_del; QWidget *m_box; QList<Knob *> m_knobs;
};

class EqEditor : public QWidget {
    Q_OBJECT
public:
    explicit EqEditor(QWidget *p = nullptr);
    void set(const QList<double> &v, bool on);
signals:
    void edited(const QList<double> &v, bool on);
private:
    friend class EqCurve;
    class EqCurve *m_curve; QCheckBox *m_on; QList<double> m_v = QList<double>(9, .5); bool m_busy = false;
};
