#include "audio.h"
#include "platform.h"
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <rubberband/rubberband-c.h>

static bool ffmpeg(const QStringList &a, QString *err) { QProcess p; p.start(toolPath("ffmpeg"), QStringList{"-y", "-nostdin", "-loglevel", "error"} + a); if (!p.waitForStarted()) { *err = toolMissing("ffmpeg"); return false; } p.waitForFinished(-1); if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true; *err = "No pude leer el audio: " + QString::fromUtf8(p.readAllStandardError()).left(300); return false; }
std::shared_ptr<const Pcm> decodeAudio(const QByteArray &d, const QString &suf, QString *err) {
    QTemporaryDir t; const QString in = t.filePath("a." + suf), out = t.filePath("a.f32"); { QFile f(in); if (!f.open(QIODevice::WriteOnly) || f.write(d) != d.size()) { *err = f.errorString(); return {}; } } if (!ffmpeg({"-i", in, "-vn", "-ac", "2", "-ar", "48000", "-f", "f32le", out}, err)) return {};
    QFile f(out); if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return {}; } const QByteArray b = f.readAll(); const size_t n = b.size() / 8; auto p = std::make_shared<Pcm>(); p->l.resize(n); p->r.resize(n); for (size_t i = 0; i < n; ++i) { float v[2]; std::memcpy(v, b.constData() + i * 8, 8); p->l[i] = v[0]; p->r[i] = v[1]; }
    for (size_t i = 0; i < n; i += Pcm::block) { float m = 0; for (size_t k = i; k < qMin(n, i + Pcm::block); ++k) m = std::max(m, std::max(std::abs(p->l[k]), std::abs(p->r[k]))); p->peaks.push_back(m); } return p;
}
QByteArray toOgg(const QString &path, QString *err) { QTemporaryDir t; const QString out = t.filePath("a.ogg"); if (!ffmpeg({"-i", path, "-vn", "-map_metadata", "-1", "-c:a", "libvorbis", "-q:a", "5", out}, err)) return {}; QFile f(out); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

double SyncMap::sec(double t) const { if (pts.empty()) return 0; auto it = std::upper_bound(pts.begin(), pts.end(), t, [](double v, const P &p) { return v < p.tick; }); const P &p = it == pts.begin() ? pts.front() : *(it - 1); return p.sec + (t - p.tick) / PPQ * 60 / p.qpm; }
double SyncMap::tick(double s) const { if (pts.empty()) return 0; auto it = std::upper_bound(pts.begin(), pts.end(), s, [](double v, const P &p) { return v < p.sec; }); const P &p = it == pts.begin() ? pts.front() : *(it - 1); return p.tick + (s - p.sec) * p.qpm / 60 * PPQ; }
SyncMap syncMap(const Score &s, const Performance &perf) {
    SyncMap m; for (auto &q : s.audio.sync) { int k = 0; for (auto &o : perf.order) if (o.bar == q.bar && k++ == q.occ) { m.pts.push_back({o.start + q.pos * o.len, (q.frame - s.audio.padding) / 44100.0, q.tempo}); break; } }
    std::stable_sort(m.pts.begin(), m.pts.end(), [](auto &a, auto &b) { return a.tick < b.tick; }); std::vector<SyncMap::P> c; for (auto &p : m.pts) if (c.empty() || (p.tick > c.back().tick + 1 && p.sec > c.back().sec + .001)) c.push_back(p); m.pts = c; for (size_t i = 0; i < m.pts.size(); ++i) { auto &p = m.pts[i]; if (i + 1 < m.pts.size()) p.qpm = (m.pts[i + 1].tick - p.tick) / PPQ / (m.pts[i + 1].sec - p.sec) * 60; if (!(p.qpm > 1 && p.qpm < 5000)) p.qpm = perf.qpm(p.tick); } return m;
}
void followAudio(Performance &p, const SyncMap &m) { if (m.empty()) return; p.tempos.clear(); for (auto &x : m.pts) p.tempos.push_back({p.tempos.empty() ? 0 : x.tick, x.qpm}); }

AudioVoice::~AudioVoice() { if (m_rb) rubberband_delete(reinterpret_cast<RubberBandState>(m_rb)); }
void AudioVoice::prime(double pos, double rate) {
    auto rb = reinterpret_cast<RubberBandState>(m_rb); if (!rb) { rb = rubberband_new(Pcm::rate, 2, RubberBandOptionProcessRealTime | RubberBandOptionPitchHighConsistency | RubberBandOptionChannelsTogether, 1, 1); rubberband_set_max_process_size(rb, 512); m_rb = reinterpret_cast<RubberBandState_ *>(rb); }
    rubberband_reset(rb); rubberband_set_time_ratio(rb, 1 / rate); rubberband_set_pitch_scale(rb, std::pow(2, semis / 12)); m_rate = rate; m_semis = semis; m_feed = pos; int pad = rubberband_get_preferred_start_pad(rb); m_drop = rubberband_get_start_delay(rb); static const float z[512] = {}; const float *in[2] = {z, z}; while (pad > 0) { const int k = qMin(pad, 512); rubberband_process(rb, in, k, 0); pad -= k; }
}
void AudioVoice::mix(float *l, float *r, int n, double tick, double rate) {
    if (!pcm || map.empty() || !audible || rate <= 0) { m_pos = -1e18; return; } const double want = map.sec(tick) * Pcm::rate; const bool direct = std::abs(rate - 1) < 1e-4 && std::abs(semis) < 1e-4; if (direct != (m_rate == 1 && m_semis == 0)) m_pos = -1e18;
    if (std::abs(m_pos - want) > (direct ? 480 : 1900)) { m_pos = std::round(want); m_fade = 256; if (!direct) prime(m_pos, rate); else { m_rate = 1; m_semis = 0; } }
    float a[256], b[256]; n = qMin(n, 256); if (direct) for (int i = 0; i < n; ++i) { a[i] = at(pcm->l, m_pos + i); b[i] = at(pcm->r, m_pos + i); }
    else { auto rb = reinterpret_cast<RubberBandState>(m_rb); if (rate != m_rate) rubberband_set_time_ratio(rb, 1 / (m_rate = rate)); if (semis != m_semis) rubberband_set_pitch_scale(rb, std::pow(2, (m_semis = semis) / 12)); int got = 0, guard = 0; while (got < n && guard++ < 400) { const int av = rubberband_available(rb); if (av > 0 && m_drop > 0) { float x[256], y[256]; float *o[2] = {x, y}; m_drop -= rubberband_retrieve(rb, o, qMin(qMin(av, m_drop), 256)); continue; } if (av > 0) { float *o[2] = {a + got, b + got}; got += rubberband_retrieve(rb, o, qMin(av, n - got)); continue; } float x[256], y[256]; for (int i = 0; i < 256; ++i) { x[i] = at(pcm->l, m_feed + i); y[i] = at(pcm->r, m_feed + i); } m_feed += 256; const float *in[2] = {x, y}; rubberband_process(rb, in, 256, 0); } for (; got < n; ++got) a[got] = b[got] = 0; }
    m_pos += n * rate; const float gl = gain * std::min(1.0, 2 * (1 - pan)), gr = gain * std::min(1.0, 2 * pan); for (int i = 0; i < n; ++i) { const float f = m_fade > 0 ? 1 - m_fade-- / 256.f : 1; l[i] += a[i] * gl * f; r[i] += b[i] * gr * f; }
}
