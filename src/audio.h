// Pista de audio: decodificación, sincronía con la partitura y cambio de velocidad y tono.
#pragma once
#include "playback.h"
#include <memory>
#include <vector>
struct Pcm { std::vector<float> l, r; std::vector<float> peaks; static constexpr int rate = 48000, block = 240; double seconds() const { return double(l.size()) / rate; } };
std::shared_ptr<const Pcm> decodeAudio(const QByteArray &data, const QString &suffix, QString *err);  // usa ffmpeg
QByteArray toOgg(const QString &path, QString *err);
struct SyncMap {  // tick de la interpretación ↔ segundos dentro del archivo
    struct P { double tick, sec, qpm; }; std::vector<P> pts;
    bool empty() const { return pts.empty(); }
    double sec(double tick) const, tick(double sec) const;
};
SyncMap syncMap(const Score &, const Performance &);
void followAudio(Performance &, const SyncMap &);  // el tempo pasa a ser el de la grabación

struct RubberBandState_;
class AudioVoice {
public:
    ~AudioVoice();
    std::shared_ptr<const Pcm> pcm; SyncMap map; double gain = .8, pan = .5, semis = 0; bool audible = true;
    void reset() { m_pos = -1e18; }
    void mix(float *l, float *r, int n, double tick, double rate);  // rate: segundos de audio por segundo real
private:
    float at(const std::vector<float> &v, double i) const { return i >= 0 && i < v.size() ? v[size_t(i)] : 0; }
    void prime(double pos, double rate);
    RubberBandState_ *m_rb = nullptr; double m_pos = -1e18, m_feed = 0, m_rate = 1, m_semis = 0; int m_drop = 0, m_fade = 0;
};
