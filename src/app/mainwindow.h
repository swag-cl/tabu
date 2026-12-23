#pragma once
#include "../engine.h"
#include "dialogs.h"
#include "document.h"
#include <QMainWindow>
#include <QMap>
#include <QTimer>
class ScoreView; class TrackPanel; class InstrumentPanel; class AudioPanel; class Inspector; class Lcd; class QTabWidget; class QStackedWidget; class QListWidget; class QSplitter; class QSpinBox; class QToolButton; class QLabel; class QScrollArea; class QComboBox;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;
    bool open(const QString &path);
    void newScore(const QString &kind);
    QAction *action(const QString &id) const { return m_actions.value(id); }
    Document *doc() const;
    ScoreView *view() const;
    Engine &engine() { return *m_engine; }
    static bool convert(const QString &in, const QString &out, QString *err);
public slots:
    void notify(const QString &text);
protected:
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    using Run = std::function<void()>;
    using On = std::function<bool()>;
    QAction *add(const QString &id, const QString &text, const QString &keys, Run run, On on = {}, int glyph = 0, const QString &label = {}, bool needsDoc = true);
    void buildActions(), buildMenus(), buildBar(), buildPalette(), buildStart(), refreshStart();
    void addTab(Document *d);
    bool save(Document *d, bool as), closeTab(int i), confirmClose(Document *d);
    void exportAs(const QString &kind), printScore();
    void current(), refresh(), tick(), reload();
    void togglePlay(bool fromStart = false), updateLoop(), palette_(), trainer();
    double tickFor(int bar, double t) const;
    void freeSounds(), importRse(const QStringList &files, bool download = false), autosave(), loadAudio(Document *), addAudio(), panels();
    QMap<QString, QAction *> m_actions; QMap<QString, On> m_on; QMap<QString, QAction *> m_chars; QList<QAction *> m_needDoc, m_all;
    std::unique_ptr<Engine> m_engine; Document *m_loaded = nullptr;
    QTabWidget *m_tabs; QStackedWidget *m_stack; QWidget *m_start; QListWidget *m_recent; QSplitter *m_split, *m_vsplit;
    QScrollArea *m_paletteBox; Inspector *m_inspector; TrackPanel *m_tracks; InstrumentPanel *m_instr; AudioPanel *m_audio; Lcd *m_lcd; QSpinBox *m_speed; QComboBox *m_zoom; QLabel *m_note;
    QTimer m_timer, m_reload, m_auto, m_noteTimer; bool m_dark = false; dialogs::Scale m_scale{0, {}};
};
