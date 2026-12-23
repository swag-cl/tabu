#pragma once
#include "document.h"
#include <QToolButton>
#include <QWidget>
class QAction;
class QScrollBar;
class QTabWidget;

// Botón que dibuja un símbolo musical (SMuFL) o un texto corto con los colores del tema.
class GlyphButton : public QToolButton {
    Q_OBJECT
public:
    GlyphButton(QAction *a, QWidget *p = nullptr);
    QSize sizeHint() const override { return {30, 28}; }
protected:
    void paintEvent(QPaintEvent *) override;
};

class Lcd : public QWidget {
    Q_OBJECT
public:
    explicit Lcd(QWidget *p = nullptr);
    struct Data { QString track, bar, beat, time, sig, tempo, key; bool bad = false; double progress = 0; int beats = 4, beatNow = -1; } data;
    void set(const Data &d) { data = d; update(); }
signals:
    void tempoClicked();
    void signatureClicked();
    void keyClicked();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    QRectF m_tempo, m_sig, m_key;
};

// Vista global: pistas con mezclador a la izquierda y línea de tiempo a la derecha.
class TrackPanel : public QWidget {
    Q_OBJECT
public:
    explicit TrackPanel(QWidget *p = nullptr);
    void setDocument(Document *);
    void setPlayBar(int bar);
    QSize sizeHint() const override { return {900, 210}; }
    QSize minimumSizeHint() const override { return {500, 110}; }
    double master = 1;
signals:
    void barClicked(int bar);
    void masterChanged(double);
    void trackMenu(QPoint);
    void addTrack();
    void visibilityChanged();
    void renameTrack();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    enum Part { None, Name, Eye, Mute, Solo, Vol, Pan, Eq, Cells, Ruler, Master, Add };
    Part part(QPointF p, int &row) const;
    QRectF rect(Part, int row) const;
    void ranges(), drag(QPointF), showEq(int row);
    QPair<int, double> here() const;  // compás y posición que manda sobre volumen y paneo
    Document *m_doc = nullptr;
    QScrollBar *m_h, *m_v;
    Part m_drag = None;
    int m_row = 0, m_play = -1;
};

// Pista de audio: forma de onda, compases y puntos de sincronía.
class AudioPanel : public QWidget {
    Q_OBJECT
public:
    explicit AudioPanel(QWidget *p = nullptr);
    void setDocument(Document *);
    void setPerformance(std::shared_ptr<const Performance>);
    void setPlayhead(double tick, bool playing);
    void refresh();
    QSize sizeHint() const override { return {900, 150}; }
signals:
    void addRequested();
    void seek(double tick);
private:
    friend class WaveView;
    class WaveView *m_wave;
    QToolButton *m_add, *m_on, *m_mute, *m_solo, *m_del; class QSlider *m_vol; class QComboBox *m_filter; class QSpinBox *m_semi, *m_cent; class QDoubleSpinBox *m_start; class QLabel *m_name;
    Document *m_doc = nullptr;
    bool m_busy = false;
};

// Diapasón, teclado o batería, según la pista.
class InstrumentPanel : public QWidget {
    Q_OBJECT
public:
    explicit InstrumentPanel(QWidget *p = nullptr);
    void setDocument(Document *);
    void setSounding(const BeatRef &r, bool on);  // durante la reproducción
    void setScale(int root, const QList<int> &steps) { m_root = root; m_scale = steps; update(); }
    QSize sizeHint() const override { return {900, 170}; }
    QSize minimumSizeHint() const override { return {500, 130}; }
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    double fretX(int f) const;
    QRectF keyRect(int midi) const;
    QRectF pad(int i) const;
    Document *m_doc = nullptr;
    BeatRef m_ref;
    bool m_live = false;
    int m_root = 0;
    QList<int> m_scale;
};

// Inspector: información de la canción y de la pista.
class Inspector : public QWidget {
    Q_OBJECT
public:
    explicit Inspector(QWidget *p = nullptr);
    void setDocument(Document *);
    void refresh();
    void showTrack(bool focusName = false), showSong();
signals:
    void tuningRequested(); void soundsRequested();
private:
    struct Ui; Ui *u;
    int m_sel = 0, m_track = -1, m_at = -1;  // sonido elegido en la lista
    Document *m_doc = nullptr;
    bool m_busy = false;
};
QString trackKindIcon(const Track &);
