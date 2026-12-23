// Grabado: convierte el modelo en sistemas con primitivas vectoriales y posiciones consultables.
#pragma once
#include "model.h"
#include <QHash>
#include <QPainterPath>
#include <QRectF>
class QPainter;

enum class Ink { Normal, Faint, Error, Accent, Paper, Line };
struct Item {
    enum Kind { Glyph, Text, Line, Path, Rect } kind;
    Ink ink = Ink::Normal;
    double x = 0, y = 0, x2 = 0, y2 = 0, size = 0;  // size: escala del glifo, grosor o cuerpo del texto
    int cp = 0, align = 0;                          // align: -1 izquierda, 0 centro, 1 derecha
    bool bold = false, italic = false, serif = false;
    QString text;
    QPainterPath path;
};
struct BeatPos { BeatRef ref; double x = 0, end = 0, tick = 0; int system = 0; };
struct StaffPos { int track, staff; double stdY = -1, tabY = -1, top = 0, bottom = 0; int strings = 0; };
struct BarPos { int bar; double x, w, content; QList<QPair<double, double>> ticks; };  // (tick, x)
struct System { QRectF rect; QList<BarPos> bars; QList<StaffPos> staves; QList<Item> items; };
struct Layout {
    double sp = 7;
    QSizeF size;
    QList<QRectF> pages;
    QList<Item> header;
    QList<System> systems;
    QList<BeatPos> beats;
    QHash<QString, int> index;  // clave de BeatRef → beats
    QList<int> barSystem;
    static QString key(const BeatRef &r) { return QString("%1.%2.%3.%4.%5").arg(r.track).arg(r.staff).arg(r.bar).arg(r.voice).arg(r.beat); }
    const BeatPos *find(const BeatRef &r) const { auto i = index.find(key(r)); return i == index.end() ? nullptr : &beats[*i]; }
    double xAt(int bar, double tick) const;
    const StaffPos *staffPos(int system, int track, int staff) const;
    bool hit(QPointF p, int voice, BeatRef &ref, int &string) const;
};
struct LayoutOptions { QList<int> tracks; double width = 980, height = 1386, margin = 56; bool paged = true, horizontal = false, chordsTop = true; int editingBar = -1; };
Layout engrave(const Score &, const LayoutOptions &);
struct InkSet { QColor normal, faint, error, accent, paper, line; };
InkSet paperInks(bool dark = false);
void paintItems(QPainter &, const QList<Item> &, const InkSet &);
void paintGlyph(QPainter &, int cp, QPointF at, double sp, const QColor &);
void loadMusicFont();
double pitchY(const Track &, const Bar &, int midi, int key);     // altura en espacios desde la línea superior
int pitchAt(const Track &, const Bar &, double y, int key);       // nota de la armadura más cercana
