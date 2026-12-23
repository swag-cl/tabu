#pragma once
#include "audio.h"
#include "effects.h"
#include "rse.h"
#include <map>
#include <QObject>
#include <atomic>
#include <memory>
#include <mutex>
typedef struct _fluid_synth_t fluid_synth_t;
typedef struct _fluid_hashtable_t fluid_settings_t;
typedef struct _fluid_audio_driver_t fluid_audio_driver_t;
class Engine : public QObject {
    Q_OBJECT
public:
    explicit Engine(bool offline = false, QObject *p = nullptr);
    ~Engine() override;
    bool ok() const { return m_sf >= 0; }
    bool audio() const { return m_driver; }
    QString error() const { return m_error; }
    void load(const Score &);
    void mix(const Score &);  // volumen, paneo, silencio y solo, en caliente
    void play(double tick), stop();
    bool playing() const { return m_playing; }
    double tick() const { return m_tick; }
    bool counting() const { return m_count > 0; }
    void setAudio(std::shared_ptr<const Pcm> p) { std::lock_guard g(m_mx); m_pcm = std::move(p); }
    bool synced() const { return m_synced; }
    std::shared_ptr<const Performance> performance() const { return m_perf; }
    void preview(int track, int key, int sound = -1);
    void setLoop(bool on, double a = 0, double b = 0);
    void render(float *l, float *r, int n);
    bool exportWav(const Score &, const QString &path, QString *err);
    std::atomic<double> speed{1.0}, fixedBpm{0}, metronome{.7}, master{1};
    std::atomic<bool> click{false}, countIn{false};
    std::atomic<int> trainerStep{0}, trainerMax{100};  // sube la velocidad en cada vuelta del loop
signals:
    void finished();
private:
    void apply(const Ev &), silence(), program(), banks(const Score &); std::map<QString, int> m_rse; quint32 m_rnd = 1;
    fluid_settings_t *m_set = nullptr, *m_out = nullptr; fluid_synth_t *m_syn = nullptr; fluid_audio_driver_t *m_driver = nullptr; int m_sf = -1; QString m_error;
    AudioVoice m_audio; std::shared_ptr<const Pcm> m_pcm; std::atomic<bool> m_synced{false};
    // Cada pista suena por separado para pasar por sus efectos, su ecualizador y su volumen, en ese orden.
    struct Bus {
        std::vector<QList<Fx>> spec; std::vector<std::unique_ptr<FxChain>> chains; std::vector<bool> dirty; std::vector<int> gm; bool rse = true, eqOn = false; QString style; int sound = 0, wah = 0; bool audible = true;
        std::unique_ptr<FxUnit> eq, tone, wahUnit; double vol = .8, pan = .5; float gl = 0, gr = 0; std::vector<int> lanes;
        struct Src { int sf = -1; RseBank bank; float trim = 1; std::unique_ptr<FxChain> amp; }; std::vector<Src> src;  // banco RSE de cada sonido
        const Src *rseSrc() const { return !lanes.empty() && sound < int(src.size()) && src[sound].sf >= 0 ? &src[sound] : nullptr; }
        bool fits(const Track &) const; void set(const Track &); int program(int p) const; void run(float *l, float *r, int n, double qpm);
    };
    static constexpr int kBus = 32, kOwn = kBus - 1;  // la última ranura es del metrónomo
    int sfload(const QString &file, bool reset); void hit(const Bus &, int chan, bool drum, int key, int vel);
    void pick(const Bus &, int chan, bool drum, int gm, int art);
    void route(const Score &), gains(Bus &, float *l, float *r, int n);
    std::vector<std::unique_ptr<Bus>> m_bus; std::vector<int> m_phys; std::vector<std::vector<int>> m_slotTracks; FxChain m_master; QList<Fx> m_masterSpec; std::unique_ptr<FxUnit> m_filter; int m_filterKind = 6; std::vector<float> m_buf;
    int phys(int c) const { return c < int(m_phys.size()) ? m_phys[c] : 0; }
    void chase(size_t next);  // deja sonido, volumen, paneo y wah como estarían en ese punto
    std::timed_mutex m_mx; std::shared_ptr<const Performance> m_perf;
    std::atomic<bool> m_playing{false}; std::atomic<double> m_tick{0}, m_count{0}; size_t m_next = 0; double m_nextClick = 0, m_loopA = 0, m_loopB = 0; bool m_loop = false; double m_rate = 48000; int m_clickOff = 0;
};
