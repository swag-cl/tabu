#pragma once
#include "document.h"
#include <optional>
class QWidget;
namespace dialogs {
void signature(QWidget *, Document *);
void keySignature(QWidget *, Document *);
void tempo(QWidget *, Document *);
void section(QWidget *, Document *);
void repeats(QWidget *, Document *);
void directions(QWidget *, Document *);
void bend(QWidget *, Document *, bool whammy);
void chord(QWidget *, Document *);
void text(QWidget *, Document *);
void lyrics(QWidget *, Document *);
void trill(QWidget *, Document *);
void barre(QWidget *, Document *);
void fermata(QWidget *, Document *);
void mixChange(QWidget *, Document *, bool pan);
void harmonic(QWidget *, Document *);
void tuplet(QWidget *, Document *);
void tuning(QWidget *, Document *);
void transpose(QWidget *, Document *);
QString trackKind(QWidget *);
struct Scale { int root; QList<int> steps; };
std::optional<Scale> scale(QWidget *, const Scale &);
}
