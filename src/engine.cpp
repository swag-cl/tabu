#include "engine.h"
#include "platform.h"
#include <QDataStream>
#include <chrono>
#include <QFile>
#include <QSaveFile>
#include <cmath>
#include <fluidsynth.h>
static constexpr int kClick = 255;  // 255 % 32 = 31, su propia ranura
static int audioCb(void *d, int len, int, float **, int nout, float **out) { if (nout < 2) return 0; static_cast<Engine *>(d)->render(out[0], out[1], len); return 0; }

Engine::Engine(bool offline, QObject *p) : QObject(p) {
    fluid_set_log_function(FLUID_WARN, nullptr, nullptr); fluid_set_log_function(FLUID_INFO, nullptr, nullptr);
    m_set = new_fluid_settings(); fluid_settings_setint(m_set, "synth.midi-channels", 256); fluid_settings_setint(m_set, "synth.polyphony", 512); fluid_settings_setint(m_set, "synth.audio-channels", kBus); fluid_settings_setint(m_set, "synth.audio-groups", kBus); fluid_settings_setnum(m_set, "synth.gain", .42); fluid_settings_setnum(m_set, "synth.sample-rate", m_rate); fluid_settings_setint(m_set, "synth.cpu-cores", offline ? 1 : 2);
    m_syn = new_fluid_synth(m_set);
    for (auto &f : gmSoundfonts()) if ((m_sf = sfload(f, true)) >= 0) break;
    if (m_sf < 0) { m_error = "No encontré el banco de sonidos General MIDI (en Fedora: fluid-soundfont-gm)."; return; }
    fluid_synth_set_channel_type(m_syn, kClick, CHANNEL_TYPE_DRUM); fluid_synth_program_select(m_syn, kClick, m_sf, 128, 0); m_buf.resize(size_t(64 * (kBus * 2 + 8)));
    if (offline) return;
    // La salida es estéreo y lleva su propia configuración: en Windows no acepta las ranuras internas del sintetizador.
    m_out = new_fluid_settings(); fluid_settings_setnum(m_out, "synth.sample-rate", m_rate); fluid_settings_setint(m_out, "audio.period-size", 256); fluid_settings_setint(m_out, "audio.periods", 3);
    for (const char *d : audioDrivers()) { if (fluid_settings_setstr(m_out, "audio.driver", d) != FLUID_OK) continue; if ((m_driver = new_fluid_audio_driver2(m_out, audioCb, this))) break; }
    if (!m_driver) m_error = "No pude abrir la salida de audio.";
}
int Engine::sfload(const QString &f, bool reset) { for (auto &p : nativePaths(f)) if (const int id = fluid_synth_sfload(m_syn, p.constData(), reset); id >= 0) return id; return -1; }
Engine::~Engine() { if (m_driver) delete_fluid_audio_driver(m_driver); if (m_syn) delete_fluid_synth(m_syn); if (m_set) delete_fluid_settings(m_set); if (m_out) delete_fluid_settings(m_out); }
// ---------- Pistas ----------
bool Engine::Bus::fits(const Track &t) const { if (int(chains.size()) != t.sounds.size()) return false; for (size_t i = 0; i < chains.size(); ++i) if (!chains[i]->matches(t.sounds[i].chain)) return false; return true; }
void Engine::Bus::set(const Track &t) {
    if (!fits(t)) { chains.clear(); spec.clear(); for (auto &s : t.sounds) { chains.push_back(std::make_unique<FxChain>(s.chain)); spec.push_back(s.chain); } }
    dirty.assign(t.sounds.size(), false); for (int i = 0; i < t.sounds.size(); ++i) { if (spec[i] != t.sounds[i].chain) { spec[i] = t.sounds[i].chain; chains[i]->update(spec[i]); } dirty[i] = fxDirty(spec[i]); }
    gm.clear(); for (auto &x : t.sounds) gm.push_back(x.program); rse = t.rse; if (!eq) eq = makeTrackEq(); eq->set(t.eq); eqOn = t.eqOn; if (style != t.style) { style = t.style; tone = makeStyleTone(style); } if (!wahUnit) wahUnit = makeUnit(makeFx("E37_WahBaby")); sound = qMin(sound, int(chains.size()) - 1);
}
// Si la cadena ya distorsiona, la muestra tiene que ser limpia.
int Engine::Bus::program(int p) const { return rse && (p == 29 || p == 30) && dirty[sound] ? 27 : p; }
// Los bancos RSE de guitarra eléctrica son limpios: si la pista pide distorsión y su cadena no la da, pasa por un ampli.
void Engine::Bus::run(float *l, float *r, int n, double qpm) {
    if (auto *u = rseSrc()) { for (int i = 0; i < n; ++i) { l[i] *= u->trim; r[i] *= u->trim; } if (u->amp && !(rse && dirty[sound])) { u->amp->tempo(qpm); u->amp->run(l, r, n); } }
    if (rse) {
        float il[64], ir[64], ol[64] = {}, or_[64] = {}; std::copy(l, l + n, il); std::copy(r, r + n, ir);
        for (int i = 0; i < int(chains.size()); ++i) { float a[64] = {}, b[64] = {}; if (i == sound) { std::copy(il, il + n, a); std::copy(ir, ir + n, b); } if (chains[i]->empty()) { if (i != sound) continue; } else { chains[i]->tempo(qpm); chains[i]->run(a, b, n); } for (int k = 0; k < n; ++k) { ol[k] += a[k]; or_[k] += b[k]; } }  // las otras cadenas terminan su cola
        std::copy(ol, ol + n, l); std::copy(or_, or_ + n, r); if (tone) tone->run(l, r, n);
    }
    if (wah) wahUnit->run(l, r, n); if (eqOn) eq->run(l, r, n);
}
void Engine::gains(Bus &b, float *l, float *r, int n) {
    const double a = b.pan * M_PI / 2, v = b.audible ? b.vol * M_SQRT2 : 0; const float tl = float(v * std::cos(a)), tr = float(v * std::sin(a)), dl = (tl - b.gl) / n, dr = (tr - b.gr) / n;
    for (int i = 0; i < n; ++i) { b.gl += dl; b.gr += dr; l[i] *= b.gl; r[i] *= b.gr; } b.gl = tl; b.gr = tr;
}
void Engine::route(const Score &s) {
    // FluidSynth manda cada canal a la ranura «canal % 32»: hay ocho canales por ranura.
    std::vector<std::vector<int>> of(s.tracks.size()); for (size_t c = 0; c < m_perf->chans.size(); ++c) of[m_perf->chans[c].track].push_back(int(c));
    int own = 0, used = 0; const int nt = int(of.size()); for (int t = 0; t < nt; ++t) { const int need = qMax(1, int(of[t].size() + 7) / 8), rest = (nt - t - 1 + 7) / 8; if (used + need + rest > kOwn) break; used += need; own = t + 1; }
    m_phys.assign(m_perf->chans.size(), 0); m_slotTracks.assign(kBus, {}); int slot = 0; for (auto &b : m_bus) b->lanes.clear();
    for (int t = 0; t < own; ++t) { for (size_t k = 0; k < of[t].size(); ++k) m_phys[of[t][k]] = slot + int(k / 8) + 32 * int(k % 8); for (int k = 0; k < qMax(1, int(of[t].size() + 7) / 8); ++k) { m_bus[t]->lanes.push_back(slot); m_slotTracks[slot++] = {t}; } }
    for (int t = own; t < nt; ++t) { const int k = t - own, sl = qMin(kOwn - 1, slot + k / 8), ch = sl + 32 * (k % 8); for (int c : of[t]) m_phys[c] = ch; m_slotTracks[sl].push_back(t); }  // con muchísimas pistas, las últimas comparten ranura y no llevan efectos
}
void Engine::banks(const Score &s) {
    if (m_sf < 0) return; for (auto &t : s.tracks) for (auto &so : t.sounds) if (auto *b = rseFor(so, t.perc, t.style); b && !m_rse.count(b->id)) { QString e; const QString f = rseSoundfont(*b, &e); const int id = f.isEmpty() ? -1 : sfload(f, false); m_rse[b->id] = id; if (id < 0) qWarning("%s", qPrintable(e.isEmpty() ? "No pude cargar " + f : e)); }
}
void Engine::pick(const Bus &b, int c, bool drum, int gm, int art) {
    int sf = m_sf, bk = drum ? 128 : 0, pr = drum ? 0 : b.lanes.empty() ? gm : b.program(gm); if (auto *u = b.rseSrc(); u && u->bank.drum == drum) { sf = u->sf; bk = 0; pr = drum ? 0 : u->bank.preset(art >> 3, (art & 7) == RseNormal && gm == 28 ? RsePalmMute : art & 7); }
    int a, k, p; fluid_synth_get_program(m_syn, c, &a, &k, &p); if (a != sf || k != bk || p != pr) fluid_synth_program_select(m_syn, c, sf, bk, pr);
}
// La batería libre no trae percusión menor: esas teclas suenan con el banco general.
void Engine::hit(const Bus &b, int c, bool drum, int key, int vel) {
    auto *u = b.rseSrc(); const bool lack = drum && u && u->bank.drum && !u->bank.has(key); if (lack) fluid_synth_program_select(m_syn, c, m_sf, 128, 0); fluid_synth_noteon(m_syn, c, key, vel); if (lack) pick(b, c, true, 0, 0);
}
void Engine::program() {
    for (size_t i = 0; i < m_perf->chans.size(); ++i) { auto &h = m_perf->chans[i]; const int c = phys(i); auto &b = *m_bus[h.track]; const bool own = !b.lanes.empty(); fluid_synth_set_channel_type(m_syn, c, h.drum ? CHANNEL_TYPE_DRUM : CHANNEL_TYPE_MELODIC); pick(b, c, h.drum, h.program, 0); fluid_synth_pitch_wheel_sens(m_syn, c, 12); fluid_synth_pitch_bend(m_syn, c, 8192); fluid_synth_cc(m_syn, c, 11, 127);
        const float send = own && b.rse && !b.chains[b.sound]->empty() ? -1000.f : 0.f; fluid_synth_set_gen(m_syn, c, GEN_REVERBSEND, send); fluid_synth_set_gen(m_syn, c, GEN_CHORUSSEND, send); if (own) { fluid_synth_cc(m_syn, c, 7, 127); fluid_synth_cc(m_syn, c, 10, 64); } else { fluid_synth_cc(m_syn, c, 7, b.audible ? qRound(std::sqrt(b.vol) * 127) : 0); fluid_synth_cc(m_syn, c, 10, qRound(b.pan * 127)); } }
}
void Engine::chase(size_t next) {
    auto &e = m_perf->events; std::vector<int> pr(m_perf->chans.size(), -1), ar(pr.size(), 0); std::vector<bool> seen(m_bus.size(), false);
    for (size_t i = 0; i < e.size(); ++i) { if (e[i].track >= m_bus.size()) continue; auto &b = *m_bus[e[i].track]; if (i >= next) { if (e[i].tick > 1) break; continue; } if (e[i].type == Ev::Program) pr[e[i].chan] = e[i].a, ar[e[i].chan] = e[i].b; else if (e[i].type == Ev::Sound) b.sound = e[i].a; else if (e[i].type == Ev::Vol) b.vol = e[i].a / 10000.0; else if (e[i].type == Ev::Pan) b.pan = e[i].a / 10000.0; else if (e[i].type == Ev::Wah) { b.wah = e[i].a; if (b.wah) b.wahUnit->set({b.wah == 1 ? .85 : .2}); } }
    program(); for (size_t c = 0; c < pr.size(); ++c) if (pr[c] >= 0) pick(*m_bus[m_perf->chans[c].track], phys(c), false, pr[c], ar[c]);
}
void Engine::load(const Score &s) {
    std::vector<std::unique_ptr<Bus>> fresh; for (int i = 0; i < s.tracks.size(); ++i) { const bool keep = i < int(m_bus.size()) && m_bus[i]->fits(s.tracks[i]); fresh.push_back(keep ? nullptr : std::make_unique<Bus>()); if (!keep) { fresh[i]->set(s.tracks[i]); fresh[i]->sound = s.tracks[i].sound; } }  // se arman antes de detener el audio
    auto p = std::make_shared<Performance>(perform(s)); const SyncMap map = s.audio.present && s.audio.enabled ? syncMap(s, *p) : SyncMap{}; banks(s);
    std::vector<std::vector<Bus::Src>> src(s.tracks.size()); for (int i = 0; i < s.tracks.size(); ++i) for (auto &so : s.tracks[i].sounds) { Bus::Src u; if (auto *b = rseFor(so, s.tracks[i].perc, s.tracks[i].style)) if (auto it = m_rse.find(b->id); it != m_rse.end() && it->second >= 0) { u.sf = it->second; u.bank = *b; u.trim = float(b->trim()); if (!b->drum && (so.program == 29 || so.program == 30)) u.amp = std::make_unique<FxChain>(defaultChain(so.program, false)); } src[i].push_back(std::move(u)); }
    {
        std::lock_guard g(m_mx);
        m_audio.map = m_pcm ? map : SyncMap{}; m_audio.pcm = m_pcm; m_audio.reset(); m_synced = !m_audio.map.empty(); if (m_synced) followAudio(*p, map);
        const double keep = qMin(double(m_tick), p->length);
        if (m_perf) silence();
        for (size_t i = 0; i < fresh.size(); ++i) if (!fresh[i]) fresh[i] = std::move(m_bus[i]); m_bus.swap(fresh); m_perf = p; route(s); for (int i = 0; i < s.tracks.size(); ++i) { m_bus[i]->src = std::move(src[i]); m_bus[i]->set(s.tracks[i]); m_bus[i]->sound = s.tracks[i].sound; m_bus[i]->vol = s.tracks[i].volume; m_bus[i]->pan = s.tracks[i].pan; m_bus[i]->wah = 0; }
        m_next = std::lower_bound(p->events.begin(), p->events.end(), keep, [](const Ev &e, double t) { return e.tick < t; }) - p->events.begin(); if (m_sf >= 0) chase(m_next);
        auto &o = p->order; if (!o.empty()) { auto &b = o[p->at(keep)]; m_nextClick = b.start + std::ceil((keep - b.start - .1) / PPQ) * PPQ; } else m_playing = false;
    }
    mix(s);
}
void Engine::mix(const Score &s) {
    std::unique_ptr<FxChain> master; if (m_masterSpec != s.master && !m_master.matches(s.master)) master = std::make_unique<FxChain>(s.master); auto filter = s.audio.filter != m_filterKind ? makeAudioFilter(s.audio.filter) : nullptr;
    std::lock_guard g(m_mx); if (!m_perf || m_sf < 0) return; const auto &u = s.audio; bool solo = u.present && u.enabled && u.solo; for (auto &t : s.tracks) solo |= t.solo; m_audio.gain = u.volume; m_audio.pan = u.pan; m_audio.semis = u.semitones + u.cents / 100.0; m_audio.audible = !u.mute && (!solo || u.solo);
    if (u.filter != m_filterKind) { m_filterKind = u.filter; m_filter.swap(filter); } if (master) std::swap(m_master, *master); else if (m_masterSpec != s.master) m_master.update(s.master); m_masterSpec = s.master;
    const auto &ord = m_perf->order; const Played *o = ord.empty() ? nullptr : &ord[m_perf->at(m_tick)]; bool resend = false;
    for (int i = 0; i < s.tracks.size() && i < int(m_bus.size()); ++i) {
        auto &b = *m_bus[i]; auto &t = s.tracks[i]; const bool was = b.audible, rse = b.rse; const auto dirty = b.dirty; if (b.fits(t)) b.set(t); resend |= rse != b.rse || dirty != b.dirty || b.lanes.empty(); b.audible = solo ? t.solo : !t.mute; if (o) { const double x = (m_tick - o->start) / qMax(1.0, o->len); b.vol = t.mixAt(o->bar, x, false); b.pan = t.mixAt(o->bar, x, true); }
        if (was && !b.audible) for (size_t c = 0; c < m_perf->chans.size(); ++c) if (m_perf->chans[c].track == i) fluid_synth_all_notes_off(m_syn, phys(c));
    }
    if (resend) chase(m_next);
}
void Engine::silence() { if (m_perf) for (size_t c = 0; c < m_perf->chans.size(); ++c) { if (m_perf->chans[c].drum) fluid_synth_all_sounds_off(m_syn, phys(c)); else fluid_synth_all_notes_off(m_syn, phys(c)); fluid_synth_pitch_bend(m_syn, phys(c), 8192); } }
void Engine::play(double t) {
    std::lock_guard g(m_mx); if (!m_perf || m_sf < 0) return; if (t >= m_perf->length - 1) t = 0; silence(); m_tick = t; auto &e = m_perf->events; m_next = std::lower_bound(e.begin(), e.end(), t - .05, [](const Ev &x, double v) { return x.tick < v; }) - e.begin(); chase(m_next);
    auto &o = m_perf->order[m_perf->at(t)]; m_nextClick = o.start + std::ceil((t - o.start - .1) / PPQ) * PPQ; m_count = countIn ? qMin(o.len, PPQ * 8) : 0; m_playing = true;
}
void Engine::stop() { std::lock_guard g(m_mx); m_playing = false; m_count = 0; silence(); }
void Engine::setLoop(bool on, double a, double b) { std::lock_guard g(m_mx); m_loop = on; m_loopA = a; m_loopB = b; }
void Engine::apply(const Ev &e) {
    if (e.track >= m_bus.size()) return; auto &b = *m_bus[e.track]; const int c = phys(e.chan);
    switch (e.type) {
        case Ev::On: if (b.audible) { if (auto *u = b.rseSrc(); u && !u->bank.drum && u->bank.program >= 24) { m_rnd = m_rnd * 1664525u + 1013904223u; fluid_synth_set_gen(m_syn, c, GEN_FINETUNE, float(int(m_rnd >> 24) % 7 - 3)); } hit(b, c, m_perf->chans[e.chan].drum, e.a, e.b); } break; case Ev::Off: fluid_synth_noteoff(m_syn, c, e.a); break; case Ev::Bend: fluid_synth_pitch_bend(m_syn, c, e.a); break; case Ev::Expr: fluid_synth_cc(m_syn, c, 11, e.a); break;
        case Ev::Program: pick(b, c, false, e.a, e.b); break;
        case Ev::Sound: { b.sound = qBound(0, int(e.a), int(b.chains.size()) - 1); const float send = !b.lanes.empty() && b.rse && !b.chains[b.sound]->empty() ? -1000.f : 0.f; for (size_t k = 0; k < m_perf->chans.size(); ++k) if (m_perf->chans[k].track == e.track) { fluid_synth_set_gen(m_syn, phys(k), GEN_REVERBSEND, send); fluid_synth_set_gen(m_syn, phys(k), GEN_CHORUSSEND, send); if (!b.rseSrc()) fluid_synth_set_gen(m_syn, phys(k), GEN_FINETUNE, 0); if (m_perf->chans[k].drum) pick(b, phys(k), true, 0, 0); } break; }
        case Ev::Vol: b.vol = e.a / 10000.0; if (b.lanes.empty()) fluid_synth_cc(m_syn, c, 7, b.audible ? qRound(std::sqrt(b.vol) * 127) : 0); break; case Ev::Pan: b.pan = e.a / 10000.0; if (b.lanes.empty()) fluid_synth_cc(m_syn, c, 10, qRound(b.pan * 127)); break;
        case Ev::Wah: b.wah = e.a; if (b.wah) b.wahUnit->set({b.wah == 1 ? .85 : .2}); break; default: break; }
}
void Engine::preview(int track, int key, int sound) {
    std::lock_guard g(m_mx); if (m_playing || !m_perf || m_sf < 0 || track >= int(m_bus.size())) return;
    for (size_t i = 0; i < m_perf->chans.size(); ++i) if (m_perf->chans[i].track == track) { auto &b = *m_bus[track]; auto &h = m_perf->chans[i]; const int c = phys(i); fluid_synth_all_notes_off(m_syn, c); if (sound >= 0) apply({0, Ev::Sound, quint16(i), qint16(sound), 0, quint16(track)}); if (!h.drum) pick(b, c, false, sound >= 0 && sound < int(b.gm.size()) ? b.gm[sound] : h.program, qMax(0, key - 3) << 3); fluid_synth_cc(m_syn, c, 11, 127); hit(b, c, h.drum, key, 90); return; }
}
void Engine::render(float *L, float *R, int n) {
    std::unique_lock g(m_mx, std::chrono::milliseconds(3)); if (!g.owns_lock()) { std::fill(L, L + n, 0.f); std::fill(R, R + n, 0.f); return; }
    bool ended = false; for (int i = 0; i < n;) {
        int k = qMin(64, n - i); double at = -1, rate = 1; if (m_playing && m_perf) {
            const double q = fixedBpm > 0 ? double(fixedBpm) : m_perf->qpm(m_tick) * speed, step = k * q * PPQ / 60 / m_rate; auto tock = [&](bool strong) { fluid_synth_cc(m_syn, kClick, 7, int(metronome * 127)); fluid_synth_noteon(m_syn, kClick, strong ? 34 : 33, strong ? 120 : 95); };
            if (m_count > 0) { double c = m_count, bt = std::floor((c - 1e-6) / PPQ), nx = c - step; auto &o = m_perf->order[m_perf->at(m_tick)]; double full = qMin(o.len, PPQ * 8); if (c >= full - 1e-6) tock(true); else if (std::floor((nx - 1e-6) / PPQ) < bt && nx > 1) tock(false); m_count = qMax(0.0, nx); }
            else { at = m_tick; rate = q / m_perf->qpm(m_tick); double to = m_tick + step; auto &e = m_perf->events; while (m_next < e.size() && e[m_next].tick < to) apply(e[m_next++]);
                while (m_nextClick < to && m_nextClick < m_perf->length) { auto &o = m_perf->order[m_perf->at(m_nextClick + .1)]; bool dn = std::abs(m_nextClick - o.start) < 1; if (click) tock(dn); double nx = m_nextClick + PPQ; if (nx > o.start + o.len - 1) nx = o.start + o.len; m_nextClick = nx; }
                m_tick = to; double end = m_loop && m_loopB > m_loopA ? m_loopB : m_perf->length; if (to >= end) { silence(); if (m_loop) { double a = m_loopB > m_loopA ? m_loopA : 0; m_tick = a; m_next = std::lower_bound(e.begin(), e.end(), a - .05, [](const Ev &x, double v) { return x.tick < v; }) - e.begin(); auto &o = m_perf->order[m_perf->at(a)]; m_nextClick = o.start + std::ceil((a - o.start - .1) / PPQ) * PPQ; if (trainerStep > 0) speed = qMin(trainerMax / 100.0, speed + trainerStep / 100.0); } else { m_playing = false; ended = true; } } } }
        float *l = L + i, *r = R + i; std::fill(l, l + k, 0.f); std::fill(r, r + k, 0.f); i += k; if (m_sf < 0) continue;
        std::fill(m_buf.begin(), m_buf.end(), 0.f); float *out[kBus * 2], *fx[4]; for (int c = 0; c < kBus * 2; ++c) out[c] = &m_buf[size_t(c) * 64]; for (int c = 0; c < 4; ++c) fx[c] = &m_buf[size_t(kBus * 2 + c) * 64]; fluid_synth_process(m_syn, k, 4, fx, kBus * 2, out);
        auto add = [&](const float *a, const float *b) { for (int j = 0; j < k; ++j) { l[j] += a[j]; r[j] += b[j]; } }; add(fx[0], fx[1]); add(fx[2], fx[3]); const double qpm = m_perf ? m_perf->qpm(m_tick) * speed : 120;
        for (auto &b : m_bus) if (!b->lanes.empty()) { float *a = out[b->lanes[0] * 2], *c = out[b->lanes[0] * 2 + 1]; for (size_t q = 1; q < b->lanes.size(); ++q) for (int j = 0; j < k; ++j) { a[j] += out[b->lanes[q] * 2][j]; c[j] += out[b->lanes[q] * 2 + 1][j]; } b->run(a, c, k, qpm); gains(*b, a, c, k); add(a, c); }
        for (int sl = 0; sl < kOwn; ++sl) if (m_slotTracks.size() && !m_slotTracks[sl].empty() && m_bus[m_slotTracks[sl][0]]->lanes.empty()) add(out[sl * 2], out[sl * 2 + 1]);
        if (at >= 0) { float *a = &m_buf[size_t(kBus * 2 + 4) * 64], *b = &m_buf[size_t(kBus * 2 + 5) * 64]; m_audio.mix(a, b, k, at, rate); if (m_filter) m_filter->run(a, b, k); add(a, b); }
        m_master.run(l, r, k); add(out[kOwn * 2], out[kOwn * 2 + 1]); }
    const float m = master; for (int i = 0; i < n; ++i) { L[i] = std::tanh(L[i] * m); R[i] = std::tanh(R[i] * m); } if (ended) QMetaObject::invokeMethod(this, "finished", Qt::QueuedConnection);
}
bool Engine::exportWav(const Score &s, const QString &path, QString *err) {
    Engine e(true); if (!e.ok()) { *err = e.error(); return false; } e.setAudio(m_pcm); e.load(s); e.play(0); e.click = bool(click); QSaveFile f(path); if (!f.open(QIODevice::WriteOnly)) { *err = f.errorString(); return false; }
    QByteArray pcm; float l[1024], r[1024]; int tail = int(e.m_rate * 2 / 1024); while (e.playing() || tail-- > 0) { e.render(l, r, 1024); qint16 b[2048]; for (int i = 0; i < 1024; ++i) { b[2 * i] = qint16(l[i] * 32000); b[2 * i + 1] = qint16(r[i] * 32000); } pcm.append(reinterpret_cast<char *>(b), sizeof b); if (pcm.size() > 1900000000) break; }
    QDataStream d(&f); d.setByteOrder(QDataStream::LittleEndian); d.writeRawData("RIFF", 4); d << quint32(36 + pcm.size()); d.writeRawData("WAVEfmt ", 8); d << quint32(16) << quint16(1) << quint16(2) << quint32(48000) << quint32(48000 * 4) << quint16(4) << quint16(16); d.writeRawData("data", 4); d << quint32(pcm.size()); d.writeRawData(pcm.constData(), pcm.size()); if (!f.commit()) { *err = f.errorString(); return false; } return true;
}
