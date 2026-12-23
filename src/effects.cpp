#include "effects.h"
#include <algorithm>
#include <array>
#include <cmath>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace {
constexpr double kRate = 48000, kPi = 3.14159265358979323846;
double val(const QList<double> &p, int i, double def = .5) { return i < p.size() ? std::clamp(p[i], 0.0, 1.0) : def; }
double lin(double a, double b, double v) { return a + (b - a) * v; }
double expo(double a, double b, double v) { return a * std::pow(b / a, v); }
double dB(double v) { return std::pow(10, v / 20); }
float soft(float x) { return std::tanh(x); }

// ---------- Piezas ----------
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run(float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return float(y); }
    void norm(double n0, double n1, double n2, double d0, double d1, double d2) { b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
    static double w(double f, double sr) { return 2 * kPi * std::min(f, sr * .49) / sr; }
    void low(double f, double q = .7071, double sr = kRate) { const double o = w(f, sr), c = std::cos(o), a = std::sin(o) / 2 / q; norm((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a); }
    void high(double f, double q = .7071, double sr = kRate) { const double o = w(f, sr), c = std::cos(o), a = std::sin(o) / 2 / q; norm((1 + c) / 2, -1 - c, (1 + c) / 2, 1 + a, -2 * c, 1 - a); }
    void band(double f, double q, double sr = kRate) { const double o = w(f, sr), c = std::cos(o), a = std::sin(o) / 2 / q; norm(a, 0, -a, 1 + a, -2 * c, 1 - a); }
    void peak(double f, double g, double q, double sr = kRate) { const double A = std::pow(10, g / 40), o = w(f, sr), c = std::cos(o), a = std::sin(o) / 2 / q; norm(1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A); }
    void shelf(double f, double g, bool hi, double sr = kRate) {
        const double A = std::pow(10, g / 40), o = w(f, sr), c = std::cos(o), k = 2 * std::sqrt(A) * std::sin(o) / 2 * std::sqrt(2.0), s = hi ? -1 : 1;
        norm(A * ((A + 1) - s * (A - 1) * c + k), s * 2 * A * ((A - 1) - s * (A + 1) * c), A * ((A + 1) - s * (A - 1) * c - k), (A + 1) + s * (A - 1) * c + k, -s * 2 * ((A - 1) + s * (A + 1) * c), (A + 1) + s * (A - 1) * c - k);
    }
    double magnitude(double hz) const {
        const double o = 2 * kPi * hz / kRate, c = std::cos(o), s = std::sin(o), c2 = std::cos(2 * o), s2 = std::sin(2 * o);
        return std::sqrt((std::pow(b0 + b1 * c + b2 * c2, 2) + std::pow(b1 * s + b2 * s2, 2)) / (std::pow(1 + a1 * c + a2 * c2, 2) + std::pow(a1 * s + a2 * s2, 2)));
    }
};
struct OnePole { double a = 1, z = 0; void low(double f, double sr = kRate) { a = 1 - std::exp(-2 * kPi * f / sr); } float run(float x) { z += a * (x - z); return float(z); } float high(float x) { return x - run(x); } };
struct Lfo { double ph = 0; double next(double hz) { ph += hz / kRate; if (ph >= 1) ph -= 1; return std::sin(2 * kPi * ph); } double at(double off) const { return std::sin(2 * kPi * (ph + off)); } };
struct Line {
    std::vector<float> b; size_t i = 0;
    explicit Line(double seconds) : b(size_t(seconds * kRate) + 4, 0.f) {}
    void put(float x) { b[i] = x; if (++i == b.size()) i = 0; }
    float at(double d) const { d = std::clamp(d, 1.0, double(b.size() - 3)); const size_t k = size_t(d); const double f = d - k; const size_t n = b.size(), p = (i + n - k) % n, q = (p + n - 1) % n; return float(b[p] * (1 - f) + b[q] * f); }
};

// Sobremuestreo ×4: la distorsión crea armónicos que, sin esto, rebotan como notas falsas.
struct Over {
    static constexpr int N = 64, K = 4;
    static const std::array<float, N> &taps() {
        static const auto t = [] { std::array<float, N> h{}; double sum = 0; for (int i = 0; i < N; ++i) { const double x = i - (N - 1) / 2.0, fc = 20500 / (kRate * K); h[i] = float(2 * fc * std::sin(2 * kPi * fc * x) / (2 * kPi * fc * x) * (.42 - .5 * std::cos(2 * kPi * (i + .5) / N) + .08 * std::cos(4 * kPi * (i + .5) / N))); sum += h[i]; } for (auto &v : h) v /= float(sum); return h; }();
        return t;
    }
    std::array<float, N / K * 2> in{}; std::array<float, N * 2> out{}; int a = 0, b = 0;
    template <class F> float run(float x, F f) {
        const auto &h = taps(); constexpr int M = N / K; a = (a + M - 1) % M; in[a] = in[a + M] = x;
        for (int k = 0; k < K; ++k) { float v = 0; for (int j = 0; j < M; ++j) v += h[k + j * K] * in[a + j]; b = (b + N - 1) % N; out[b] = out[b + N] = f(v * K); }
        float y = 0; for (int j = 0; j < N; ++j) y += h[j] * out[b + j]; return y;
    }
};

// Red de ocho retardos realimentados con difusión a la entrada.
struct Room {
    std::vector<Line> d, ap; Line pre{.26}; std::array<OnePole, 8> damp; std::array<double, 8> len{}, g{}; Lfo mod; Biquad cut, top; double predelay = 1;
    static constexpr double base[8] = {.0297, .0371, .0411, .0437, .0479, .0533, .0599, .0677}, diff[4] = {.0047, .0036, .0127, .0093};
    Room() { for (double x : base) d.emplace_back(x * 1.8 + .002); for (double x : diff) ap.emplace_back(x + .001); }
    void set(double rt, double size, double bright, double preSeconds) { for (int i = 0; i < 8; ++i) { len[i] = base[i] * lin(.45, 1.7, size) * kRate; g[i] = std::pow(10, -3 * len[i] / kRate / rt); damp[i].low(expo(1400, 14000, bright)); } predelay = std::max(1.0, preSeconds * kRate); cut.high(110); top.low(expo(3500, 15000, bright)); }
    void run(float x, float &l, float &r) {
        pre.put(top.run(cut.run(x))); float v = pre.at(predelay);
        for (int i = 0; i < 4; ++i) { const float z = ap[i].at(diff[i] * kRate), y = z - .62f * v; ap[i].put(v + .62f * y); v = y; }
        const double m = mod.next(.6) * 5; float o[8], sum = 0; for (int i = 0; i < 8; ++i) { o[i] = damp[i].run(d[i].at(len[i] + (i & 1 ? m : -m))) * float(g[i]); sum += o[i]; }
        for (int i = 0; i < 8; ++i) d[i].put(v + o[i] - sum * .25f);
        l = (o[0] - o[2] + o[4] - o[6]) * .55f; r = (o[1] - o[3] + o[5] - o[7]) * .55f;
    }
};
struct Env { double e = 0, up = .01, dn = .001; void set(double a, double r) { up = 1 - std::exp(-1 / (a * kRate)); dn = 1 - std::exp(-1 / (r * kRate)); } double run(double x) { return e += (x > e ? up : dn) * (x - e); } };

// ---------- Amplificadores ----------
struct AmpVoice { double inHigh, pre1, pre2, bias, lowF, midF, highF, cabLow, cabHigh, cabPeak, cabGain, dip; };
class Amp : public FxUnit {
public:
    explicit Amp(FxKind k) : m_k(k) {
        m_v = k == FxKind::Stack ? AmpVoice{95, 34, 9, .16, 130, 650, 2300, 82, 4900, 2700, 5.5, -4} : k == FxKind::Vintage ? AmpVoice{80, 15, 4, .22, 140, 700, 2200, 85, 5200, 2500, 5, -3}
            : k == FxKind::Combo ? AmpVoice{70, 7, 1.7, .12, 130, 800, 2600, 80, 6200, 3000, 4, -2} : k == FxKind::CleanCombo ? AmpVoice{60, 3.5, 1.1, .06, 120, 500, 2800, 75, 6500, 3200, 3, -4}
            : AmpVoice{28, 5, 1.6, .15, 90, 500, 2000, 38, 4200, 1600, 2.5, -2};
        m_bass = k == FxKind::BassStack || k == FxKind::BassAural; m_in.high(m_v.inHigh); m_mid1.high(m_bass ? 25 : 60); m_dc.high(12); m_smooth.low(7500);
        m_cab[0].high(m_v.cabLow); m_cab[1].peak(m_v.cabLow * 1.45, 2.5, 1.1); m_cab[2].peak(420, m_v.dip, .8); m_cab[3].peak(m_v.cabPeak, m_v.cabGain, 1.1); m_cab[4].low(m_v.cabHigh, .75); m_cab[5].low(m_v.cabHigh * 1.15, .6);
        m_room.set(1.6, .35, .35, .004); set({});
    }
    void set(const QList<double> &p) override {
        double gain, bass, mid, treble, pres = .5, vol, rev = 0, tremHz = 0, trem = 0, midF = m_v.midF; bool clean = false;
        for (auto &b : m_par) b = Biquad{};
        switch (m_k) {
            case FxKind::Combo: gain = .5; treble = val(p, 0, .6); bass = val(p, 1, .55); mid = .5; pres = 1 - val(p, 2, .4); vol = .35 + val(p, 3) * .6; rev = val(p, 5, .2); m_room.set(lin(.6, 3, val(p, 4, .3)), .35, .35, .004); tremHz = val(p, 6, 0); trem = val(p, 7, 0); break;
            case FxKind::CleanCombo: vol = val(p, 0, .7); gain = vol * .8; bass = val(p, 1); mid = val(p, 2); treble = val(p, 3); rev = val(p, 4, .2); tremHz = val(p, 5, 0); trem = val(p, 6, 0); break;
            case FxKind::Vintage: bass = val(p, 0); mid = val(p, 1); treble = val(p, 2); gain = val(p, 3, .6); vol = val(p, 4, .6); break;
            case FxKind::Stack: clean = val(p, 0, 1) < .5; gain = val(p, 1, .7); bass = val(p, 2); mid = val(p, 3); treble = val(p, 4); pres = val(p, 5); vol = val(p, 6, .7); rev = val(p, 7, 0); break;
            case FxKind::BassAural: gain = val(p, 0); bass = val(p, 2); treble = val(p, 3); mid = .5; vol = val(p, 12, .6); pres = val(p, 1); for (int i = 0; i < 4; ++i) m_par[i].peak(expo(40 * std::pow(3.6, i), 160 * std::pow(3.4, i), val(p, 5 + i * 2)), (val(p, 4 + i * 2) - .5) * 20, 1.1); break;
            default: gain = val(p, 0); bass = val(p, 3); mid = val(p, 4); midF = expo(220, 2200, val(p, 5)); treble = val(p, 6); vol = val(p, 7, .7); if (val(p, 1, 0) > .5) m_par[0].shelf(3200, 6, true); if (val(p, 2, 0) > .5) { m_par[1].shelf(70, 5, false); m_par[2].peak(500, -5, .8); } break;
        }
        m_g1 = float(clean ? lin(1.2, 5, gain) : expo(m_v.pre1 * .12, m_v.pre1, gain)); m_g2 = float(clean ? 1 : m_v.pre2);
        m_low.shelf(m_v.lowF, (bass - .5) * 20, false); m_mid.peak(midF, (mid - .5) * 18, .7); m_high.shelf(m_v.highF, (treble - .5) * 20, true); m_pres.shelf(3600, (pres - .5) * 9, true);
        // El volumen compensa lo que satura el previo, para que cambiar de ampli no cambie el nivel de la canción.
        const double heat = double(m_g1) * m_g2; const double trim = dB(m_k == FxKind::CleanCombo ? 10.5 : m_k == FxKind::Combo ? 5.5 : m_k == FxKind::Vintage ? 3 : m_k == FxKind::Stack ? 7 : 5.5);
        m_out = float(vol <= .001 ? 0 : std::pow(vol / .7, .8) * .42 * trim / std::pow(1 + heat * .55, .52)); m_rev = float(rev * rev * .9); m_tremHz = lin(1.5, 9, tremHz); m_trem = float(tremHz > .001 ? trem : 0); m_bias = std::tanh(m_v.bias);
    }
    void run(float *l, float *r, int n) override {
        for (int i = 0; i < n; ++i) {
            float x = m_in.run((l[i] + r[i]) * .5f * 6.f);
            x = m_over.run(x, [&](float v) { v = soft(v * m_g1 * .16f + float(m_v.bias)) - float(m_bias); if (m_g2 > 1.05f) { v = m_inter.high(v); v = soft(v * m_g2 * .55f); } return v; });
            x = m_dc.run(m_mid1.run(x)); if (!m_bass) x = m_smooth.run(x); x = m_pres.run(m_high.run(m_mid.run(m_low.run(x)))); for (auto &b : m_par) x = b.run(x);
            x = soft(x * .9f) * 1.1f; for (auto &c : m_cab) x = c.run(x);
            if (m_trem > 0) x *= float(1 - m_trem * .5 * (1 + m_lfo.next(m_tremHz))); x *= m_out * 1.6f;
            float a = 0, b = 0; if (m_rev > 0) m_room.run(x, a, b); l[i] = x + a * m_rev; r[i] = x + b * m_rev;
        }
    }
private:
    FxKind m_k; AmpVoice m_v; bool m_bass; Over m_over; struct Hp { OnePole p; Hp() { p.low(70, kRate * 4); } float high(float x) { return p.high(x); } } m_inter;
    Biquad m_in, m_mid1, m_dc, m_smooth, m_low, m_mid, m_high, m_pres, m_cab[6], m_par[4]; Room m_room; Lfo m_lfo; double m_bias = 0, m_tremHz = 4; float m_g1 = 1, m_g2 = 1, m_out = 1, m_rev = 0, m_trem = 0;
};

// ---------- Distorsión ----------
class Drive : public FxUnit {
public:
    explicit Drive(bool fuzz) : m_fuzz(fuzz) { m_dc.high(15); m_in.high(fuzz ? 60 : 40); m_body.low(fuzz ? 9000 : 720); set({}); }
    void set(const QList<double> &p) override {
        const double drive = val(p, m_fuzz ? 2 : 0), tone = val(p, 1), level = val(p, m_fuzz ? 0 : 2, .6);
        m_g = float(m_fuzz ? expo(12, 260, drive) : expo(1.5, 70, drive)); m_out = float(level * (m_fuzz ? .3 : .62 / std::pow(1 + m_g * .1, .35)));
        if (m_fuzz) { m_lo.low(expo(1800, 350, tone)); m_hi.high(expo(500, 1300, tone)); m_mix = float(tone); } else m_lo.low(expo(1100, 7500, tone));
    }
    void run(float *l, float *r, int n) override {
        for (int i = 0; i < n; ++i) {
            const float in = m_in.run((l[i] + r[i]) * .5f * 4.f); float y;
            if (m_fuzz) { y = m_dc.run(m_over.run(in, [&](float v) { v = soft(v * m_g * .3f); return soft(v * 2.6f + .1f) - .0997f; })); y = m_lo.run(y) * (1 - m_mix) * 1.5f + m_hi.run(y) * m_mix * 1.4f; }
            else { const float lo = m_body.run(in), hi = in - lo; y = lo * .55f + m_over.run(hi, [&](float v) { v *= m_g * .3f; return v / (1 + std::abs(v)); }) * 1.4f; y = m_lo.run(m_dc.run(y)); }
            l[i] = r[i] = y * m_out * (m_fuzz ? 1 : .7f);
        }
    }
private:
    bool m_fuzz; Over m_over; Biquad m_in, m_dc, m_lo, m_hi; OnePole m_body; float m_g = 1, m_out = 1, m_mix = .5f;
};

// ---------- Modulación ----------
class Chorus : public FxUnit {
public:
    explicit Chorus(bool ensemble) : m_ens(ensemble) { set({}); }
    void set(const QList<double> &p) override { if (m_ens) { m_mix = float(val(p, 0) * .9); m_depth = val(p, 1) * .0035; m_hz = expo(.15, 6, val(p, 2)); m_tone.low(9000); } else { m_hz = expo(.1, 6, val(p, 0, .3)); m_depth = val(p, 1) * .0045; m_tone.low(expo(1800, 14000, val(p, 2))); m_mix = float(val(p, 3, .6)); } }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { const float x = (l[i] + r[i]) * .5f; m_d.put(m_tone.run(x)); const double a = m_lfo.next(m_hz), b = m_lfo.at(.25); const float d = 1 - m_mix * .3f; l[i] = l[i] * d + m_d.at((.009 + m_depth * a) * kRate) * m_mix * .75f; r[i] = r[i] * d + m_d.at((.0115 + m_depth * b) * kRate) * m_mix * .75f; } }
private:
    bool m_ens; Line m_d{.04}; Lfo m_lfo; Biquad m_tone; double m_hz = 1, m_depth = .002; float m_mix = .5f;
};
class Flanger : public FxUnit {
public:
    Flanger() { set({}); }
    void set(const QList<double> &p) override { m_hz = expo(.05, 5, val(p, 0, .3)); m_depth = val(p, 1); m_fb = float(val(p, 2) * .85); m_mix = float(val(p, 3, .6)); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { const double a = m_lfo.next(m_hz), b = m_lfo.at(.15); auto one = [&](Line &d, float x, double m, float &fb) { d.put(x + fb * m_fb); const float y = d.at((.0008 + .0032 * m_depth * (1 + m)) * kRate); fb = y; return x * (1 - m_mix * .3f) + y * m_mix * .7f; }; l[i] = one(m_a, l[i], a, m_fa); r[i] = one(m_b, r[i], b, m_fbb); } }
private:
    Line m_a{.02}, m_b{.02}; Lfo m_lfo; double m_hz = .3, m_depth = .5; float m_fb = 0, m_mix = .5f, m_fa = 0, m_fbb = 0;
};
class Phaser : public FxUnit {
public:
    Phaser() { set({}); }
    void set(const QList<double> &p) override { m_depth = val(p, 0, .7); m_hz = expo(.08, 6, val(p, 1, .35)); m_mix = float(val(p, 2, .7)); m_fb = float(val(p, 3, .3) * .75); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { const double a = m_lfo.next(m_hz), b = m_lfo.at(.1); auto one = [&](float x, double m, float *z, float &fb) { const double f = expo(250, 250 + 2600 * m_depth, .5 + .5 * m), t = std::tan(kPi * f / kRate); const float c = float((t - 1) / (t + 1)); float y = x + fb * m_fb; for (int k = 0; k < 6; ++k) { const float o = c * y + z[k]; z[k] = y - c * o; y = o; } fb = y; return x * (1 - m_mix * .5f) + y * m_mix * .5f; }; l[i] = one(l[i], a, m_za, m_fa); r[i] = one(r[i], b, m_zb, m_fc); } }
private:
    Lfo m_lfo; double m_depth = .7, m_hz = .5; float m_mix = .7f, m_fb = .2f, m_za[6] = {}, m_zb[6] = {}, m_fa = 0, m_fc = 0;
};
class Tremolo : public FxUnit {
public:
    Tremolo() { set({}); }
    void set(const QList<double> &p) override { m_hz = expo(1, 14, val(p, 0)); m_amt = float(val(p, 1)); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { const float g = 1 - m_amt * float(.5 + .5 * m_lfo.next(m_hz)); l[i] *= g; r[i] *= g; } }
private:
    Lfo m_lfo; double m_hz = 5; float m_amt = .5f;
};
class Vibrato : public FxUnit {
public:
    Vibrato() { set({}); }
    void set(const QList<double> &p) override { m_hz = expo(.8, 9, val(p, 0)); m_depth = val(p, 1, .4) * .0014; m_mix = float(val(p, 2, 1)); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { m_a.put(l[i]); m_b.put(r[i]); const double d = (.003 + m_depth * m_lfo.next(m_hz)) * kRate; l[i] = l[i] * (1 - m_mix) + m_a.at(d) * m_mix; r[i] = r[i] * (1 - m_mix) + m_b.at(d) * m_mix; } }
private:
    Line m_a{.02}, m_b{.02}; Lfo m_lfo; double m_hz = 4, m_depth = .001; float m_mix = 1;
};
// Parlante giratorio: bocina y bombo a distinta velocidad, con dos micrófonos.
class Rotary : public FxUnit {
public:
    Rotary() { for (auto &x : m_x) x.low(800); set({}); m_hz = m_target; }
    void set(const QList<double> &p) override { m_target = val(p, 0, 0) > .5 ? lin(5, 8, val(p, 1)) : lin(.4, 1.4, val(p, 1)); m_depth = val(p, 2, .7); m_drive = float(1 + val(p, 3, .2) * 7); m_level = float(val(p, 4, .7) * 1.4); }
    void run(float *l, float *r, int n) override {
        for (int i = 0; i < n; ++i) {
            m_hz += (m_target - m_hz) / (kRate * .7); const float in = (l[i] + r[i]) * .5f, x = soft(in * m_drive * 1.5f) / (m_drive * 1.5f) * std::sqrt(m_drive), lo = m_x[1].run(m_x[0].run(x)), hi = x - lo; m_h.put(hi); m_b.put(lo); const double a = m_lfo.next(m_hz), b = m_lfo.at(.25), c = m_drum.next(m_hz * .82), e = m_drum.at(.25);
            auto mic = [&](double h, double d) { return m_h.at((.0015 + .00042 * m_depth * h) * kRate) * float(1 - .42 * m_depth * (.5 - .5 * h)) + m_b.at((.0015 + .00018 * m_depth * d) * kRate) * float(1 - .28 * m_depth * (.5 - .5 * d)); };
            l[i] = mic(a, c) * m_level; r[i] = mic(b, e) * m_level;
        }
    }
private:
    Line m_h{.02}, m_b{.02}; Lfo m_lfo, m_drum; Biquad m_x[2]; double m_hz = 1, m_target = 1, m_depth = .7; float m_drive = 1, m_level = 1;
};

// ---------- Tiempo y espacio ----------
class Delay : public FxUnit {
public:
    explicit Delay(bool tape) : m_tape(tape) { m_la.low(tape ? 3200 : 9000); m_lb.low(tape ? 3200 : 9000); m_ha.high(tape ? 140 : 60); m_hb.high(tape ? 140 : 60); set({}); m_cur = m_time; }
    void set(const QList<double> &p) override { m_knob = val(p, 0, .35); m_fb = float(val(p, 1, .35) * .92); m_mix = float(val(p, 2, .3)); m_sync = val(p, 3, 1) > .5; calc(); }
    void tempo(double q) override { if (std::abs(q - m_qpm) > .01) { m_qpm = q; calc(); } }
    void run(float *l, float *r, int n) override {
        for (int i = 0; i < n; ++i) { m_cur += (m_time - m_cur) * .0002; const double w = m_tape ? m_lfo.next(.7) * .00035 : 0, d = (m_cur + w) * kRate; const float a = m_ha.run(m_la.run(m_a.at(d))), b = m_hb.run(m_lb.run(m_b.at(d))); auto sat = [&](float x) { return m_tape ? soft(x * 1.3f) / 1.3f : x; }; m_a.put(sat(l[i] + b * m_fb)); m_b.put(sat(r[i] + a * m_fb)); l[i] += a * m_mix; r[i] += b * m_mix; }
    }
private:
    void calc() { static const double div[] = {.25, 1 / 3.0, .5, .75, 1, 1.5, 2}; m_time = m_sync ? div[std::clamp(int(m_knob * 7), 0, 6)] * 60 / std::max(20.0, m_qpm) : lin(.03, 1.2, m_knob); while (m_time > 1.9) m_time /= 2; }
    bool m_tape, m_sync = true; Line m_a{2}, m_b{2}; Biquad m_la, m_lb, m_ha, m_hb; Lfo m_lfo; double m_knob = .35, m_qpm = 120, m_time = .3, m_cur = .3; float m_fb = .3f, m_mix = .3f;
};
class Reverb : public FxUnit {
public:
    explicit Reverb(FxKind k) : m_k(k) { if (k == FxKind::Spring) { m_a.band(1100, .45); } set({}); }
    void set(const QList<double> &p) override {
        double dry = val(p, 0, 1), wet = val(p, 1, .3); const double t = val(p, 2, .4);
        switch (m_k) {
            case FxKind::Hall: m_room.set(expo(.8, 7, t), lin(.6, 1, val(p, 3)), val(p, 4, .6), .01 + .2 * val(p, 5, 0)); break;
            case FxKind::Theater: m_room.set(expo(.6, 4, t), lin(.35, .8, val(p, 3)), val(p, 4, .6), .012); break;
            case FxKind::Studio: m_room.set(expo(.25, 1.6, t) * lin(.8, 1.3, val(p, 4, .2)), .22, val(p, 3), .004); break;
            case FxKind::Ambience: m_room.set(expo(.2, 1.3, t) * lin(.8, 1.3, val(p, 4, .2)), .1, val(p, 3), .002); break;
            case FxKind::Plate: m_room.set(expo(.4, 4, t) * lin(.8, 1.3, val(p, 4)), .3, lin(.4, 1, val(p, 3)), .001); break;
            default: m_room.set(expo(.5, 4, val(p, 0, .6)), .12, .3, .025); dry = 1; wet = val(p, 1, .3) * 2.2; break;
        }
        m_dry = float(dry); m_wet = float(wet * .8);
    }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { float a, b, x = (l[i] + r[i]) * .5f; if (m_k == FxKind::Spring) x = m_a.run(x); m_room.run(x, a, b); l[i] = l[i] * m_dry + a * m_wet; r[i] = r[i] * m_dry + b * m_wet; } }
private:
    FxKind m_k; Room m_room; Biquad m_a; float m_dry = 1, m_wet = .3f;
};

// ---------- Dinámica ----------
class Compressor : public FxUnit {
public:
    explicit Compressor(FxKind k) : m_k(k) { set({}); }
    void set(const QList<double> &p) override {
        m_gateThr = 0; m_ceil = 1;
        if (m_k == FxKind::Sustainer) { const double s = val(p, 0); m_thr = lin(-18, -46, s); m_ratio = lin(2, 8, s); m_env.set(.004, .18); m_gain = float(dB(lin(2, 15, s)) * val(p, 1, .6) * 2.3); m_in = 1; }
        else if (m_k == FxKind::Leveler) { m_in = float(dB((val(p, 0) - .5) * 24)); m_ratio = lin(1, 8, val(p, 1, .25)); m_thr = -24; m_env.set(.012, .25); m_gain = float(dB((val(p, 2) - .5) * 20 + (m_ratio - 1) * 3)); }
        else { const double gt = val(p, 0, 0); m_gateThr = gt > .001 ? dB(lin(-80, -24, gt)) : 0; m_gateRatio = lin(1, 8, val(p, 1, 0)); m_gain = float(dB((val(p, 2) - .5) * 24)); m_ceil = float(dB(-val(p, 3, 0) * 18)); m_thr = lin(0, -44, val(p, 4, .4)); m_ratio = lin(1, 12, std::pow(val(p, 5, .4), 1.6)); m_env.set(expo(.0005, .1, val(p, 6)), expo(.03, 1, val(p, 7))); m_in = 1; }
        m_lim.set(.0008, .08); m_gate.set(.002, .12);
    }
    void run(float *l, float *r, int n) override {
        for (int i = 0; i < n; ++i) {
            float a = l[i] * m_in, b = r[i] * m_in; const double pk = std::max(std::abs(a), std::abs(b)), e = m_env.run(pk); double g = m_gain; const double over = 20 * std::log10(e + 1e-9) - m_thr;
            if (over > -4) g *= dB(-(over < 4 ? (over + 4) * (over + 4) / 16 : over) * (1 - 1 / m_ratio)); if (m_gateThr > 0) { const double q = m_gate.run(pk); if (q < m_gateThr) g *= std::pow(std::max(q, 1e-6) / m_gateThr, m_gateRatio - 1); }
            a *= float(g); b *= float(g); const double q = m_lim.run(std::max(std::abs(a), std::abs(b))); if (q > m_ceil) { a *= float(m_ceil / q); b *= float(m_ceil / q); } l[i] = a; r[i] = b;
        }
    }
private:
    FxKind m_k; Env m_env, m_lim, m_gate; double m_thr = -20, m_ratio = 3, m_gateThr = 0, m_gateRatio = 1; float m_in = 1, m_gain = 1, m_ceil = 1;
};

// ---------- Ecualizadores ----------
struct Stereo { Biquad a, b; template <class F> void each(F f) { f(a); f(b); } };
class Graphic : public FxUnit {
public:
    explicit Graphic(FxKind k) : m_k(k) { static const std::vector<double> g{100, 200, 400, 800, 1600, 3200, 6400}, b{50, 120, 400, 500, 800, 4500, 10000}, t{32, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000}, f{32, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000}; m_f = k == FxKind::Eq7 ? g : k == FxKind::BassEq7 ? b : k == FxKind::Eq10 ? t : f; m_b.resize(m_f.size()); set({}); }
    void set(const QList<double> &p) override {
        const bool pedal = m_k == FxKind::Eq7 || m_k == FxKind::BassEq7; const int off = pedal ? 0 : 3; const double range = pedal ? 30 : val(p, 1, 0) > .5 ? 30 : 12, q = pedal ? 1.3 : m_k == FxKind::Eq10 ? 1.4 : 2.1;
        for (size_t i = 0; i < m_f.size(); ++i) { const double g = (val(p, off + int(i)) - .5) * range; m_b[i].each([&](Biquad &z) { z.peak(m_f[i], g, q); }); } m_gain = float(dB((val(p, pedal ? 7 : 2) - .5) * (pedal ? 30 : 24))); m_cut = !pedal && val(p, 0, 0) > .5; m_low.each([](Biquad &z) { z.high(75); });
    }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { float a = l[i] * m_gain, b = r[i] * m_gain; if (m_cut) { a = m_low.a.run(a); b = m_low.b.run(b); } for (auto &s : m_b) { a = s.a.run(a); b = s.b.run(b); } l[i] = a; r[i] = b; } }
private:
    FxKind m_k; std::vector<double> m_f; std::vector<Stereo> m_b; Stereo m_low; float m_gain = 1; bool m_cut = false;
};
std::array<Biquad, 5> eqBands(const QList<double> &v) { std::array<Biquad, 5> b; auto g = [&](int i) { return (val(v, i) - .5) * 30; }; b[0].shelf(90, g(0), false); b[1].peak(expo(80, 1000, val(v, 2)), g(1), .8); b[2].peak(expo(300, 6000, val(v, 4)), g(3), expo(.35, 3.5, val(v, 5))); b[3].peak(expo(1000, 12000, val(v, 7)), g(6), .8); b[4].shelf(9000, g(8), true); return b; }
class TrackEq : public FxUnit {
public:
    void set(const QList<double> &v) override { const auto b = eqBands(v); for (int i = 0; i < 5; ++i) for (Biquad *z : {&m_b[i].a, &m_b[i].b}) { Biquad q = b[i]; q.z1 = z->z1; q.z2 = z->z2; *z = q; } }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) for (auto &s : m_b) { l[i] = s.a.run(l[i]); r[i] = s.b.run(r[i]); } }
private:
    Stereo m_b[5];
};
class Tone : public FxUnit {
public:
    Tone(double hz, double g) { m_s.each([&](Biquad &z) { z.shelf(hz, g, true); }); }
    void set(const QList<double> &) override {}
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { l[i] = m_s.a.run(l[i]); r[i] = m_s.b.run(r[i]); } }
private:
    Stereo m_s;
};
class AudioFilter : public FxUnit {
public:
    explicit AudioFilter(int k) {
        auto add = [&](auto f) { Stereo s; s.each(f); m_b.push_back(s); };
        switch (k) {
            case 0: add([](Biquad &z) { z.shelf(220, 8, false); }); add([](Biquad &z) { z.shelf(700, -18, true); }); break;
            case 1: add([](Biquad &z) { z.high(260); }); add([](Biquad &z) { z.high(200); }); break;
            case 2: add([](Biquad &z) { z.shelf(300, -15, false); }); add([](Biquad &z) { z.peak(1000, 7, .6); }); add([](Biquad &z) { z.shelf(3500, -15, true); }); break;
            case 3: add([](Biquad &z) { z.peak(1000, -22, .45); }); break;
            case 4: add([](Biquad &z) { z.shelf(1200, -18, false); }); add([](Biquad &z) { z.shelf(4000, 6, true); }); break;
            case 5: add([](Biquad &z) { z.low(2600); }); add([](Biquad &z) { z.low(3000); }); break;
            default: break;
        }
    }
    void set(const QList<double> &) override {}
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) for (auto &s : m_b) { l[i] = s.a.run(l[i]); r[i] = s.b.run(r[i]); } }
private:
    std::vector<Stereo> m_b;
};

// ---------- Wah, octavador y volumen ----------
class Wah : public FxUnit {
public:
    explicit Wah(bool automatic) : m_auto(automatic) { set({}); m_env.set(.008, .16); m_pos = m_to; }
    void set(const QList<double> &p) override { if (m_auto) { m_sens = lin(2, 26, val(p, 0)); m_range = val(p, 1, .7); m_base = val(p, 2, .2) * .6; } else m_to = val(p, 0); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { if (m_auto) m_to = std::min(1.0, m_base + std::min(1.0, m_env.run(std::max(std::abs(l[i]), std::abs(r[i]))) * m_sens) * m_range); m_pos += (m_to - m_pos) * .0025; const double f = 2 * std::sin(kPi * expo(380, 2300, m_pos) / kRate); auto one = [&](float x, double &lo, double &bp) { lo += f * bp; const double hi = x - lo - .24 * bp; bp += f * hi; return float(bp * .85 + lo * .12); }; l[i] = one(l[i], m_la, m_ba); r[i] = one(r[i], m_lb, m_bb); } }
private:
    bool m_auto; Env m_env; double m_to = .5, m_pos = .5, m_sens = 10, m_range = .7, m_base = .1, m_la = 0, m_ba = 0, m_lb = 0, m_bb = 0;
};
class Octaver : public FxUnit {
public:
    Octaver() { m_track.low(180); m_t2.low(180); m_o1.low(420); m_o2.low(260); set({}); }
    void set(const QList<double> &p) override { m_g2 = float(val(p, 0, 0) * 1.6); m_dry = float(val(p, 1, .8)); m_g1 = float(val(p, 2, .6) * 1.6); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { const float x = (l[i] + r[i]) * .5f, t = m_t2.run(m_track.run(x)); if (m_up ? t < -1e-4f : t > 1e-4f) { m_up = !m_up; if (m_up) { m_f1 = -m_f1; if (m_f1 > 0) m_f2 = -m_f2; } } const float a = m_o1.run(t * m_f1) * m_g1 + m_o2.run(std::abs(t) * m_f2 * 1.2f) * m_g2; l[i] = l[i] * m_dry + a; r[i] = r[i] * m_dry + a; } }
private:
    Biquad m_track, m_t2, m_o1, m_o2; bool m_up = false; float m_f1 = 1, m_f2 = 1, m_g1 = 1, m_g2 = 0, m_dry = 1;
};
class Volume : public FxUnit {
public:
    void set(const QList<double> &p) override { const double g = val(p, 0, .76) / .76, a = val(p, 1) * kPi / 2; m_l = float(g * std::cos(a) * std::sqrt(2.0)); m_r = float(g * std::sin(a) * std::sqrt(2.0)); }
    void run(float *l, float *r, int n) override { for (int i = 0; i < n; ++i) { l[i] *= m_l; r[i] *= m_r; } }
private:
    float m_l = 1, m_r = 1;
};
}  // namespace

// ---------- Catálogo ----------
const QList<FxDef> &fxCatalog() {
    static const QList<FxDef> c = [] {
        QList<FxDef> r; const QString am = "Amplificadores", di = "Distorsión", mo = "Modulación", es = "Retardo y reverb", dy = "Dinámica", eq = "Ecualización", fi = "Filtros y tono";
        auto K = [](std::initializer_list<std::pair<const char *, double>> l) { QList<FxParam> p; for (auto &x : l) p << FxParam{QString::fromUtf8(x.first), x.second, FxParam::Knob}; return p; }; auto sw = [](QList<FxParam> p, std::initializer_list<int> i) { for (int k : i) p[k].type = FxParam::Switch; return p; };
        auto bands = [](std::initializer_list<const char *> l) { QList<FxParam> p; for (auto x : l) p << FxParam{x, .5, FxParam::Band}; return p; };
        auto add = [&](const char *id, const char *name, const QString &g, FxKind k, const char *col, QList<FxParam> p, bool amp = false) { r << FxDef{id, QString::fromUtf8(name), g, k, QColor(col), std::move(p), QString(id).startsWith("T_"), amp}; };
        add("A02_ComboAmericanClean", "American Clean", am, FxKind::CleanCombo, "#8a8f98", K({{"Volumen", .7}, {"Graves", .55}, {"Medios", .55}, {"Agudos", .5}, {"Reverb", .2}, {"Velocidad", 0}, {"Trémolo", 0}}), true);
        add("A01_ComboTop30", "Top 30", am, FxKind::Combo, "#9a6a5f", K({{"Agudos", .6}, {"Graves", .55}, {"Corte", .4}, {"Máster", .5}, {"Reverb", .2}, {"Nivel rev.", .2}, {"Velocidad", 0}, {"Trémolo", 0}}), true);
        add("A05_StackBritishVintage", "British Vintage", am, FxKind::Vintage, "#b99545", K({{"Graves", .6}, {"Medios", .6}, {"Agudos", .5}, {"Ganancia", .65}, {"Volumen", .6}}), true);
        add("A06_StackBritishStack", "British Stack", am, FxKind::Stack, "#c08a3a", sw(K({{"Distorsión", 1}, {"Ganancia", .8}, {"Graves", .6}, {"Medios", .45}, {"Agudos", .6}, {"Presencia", .55}, {"Volumen", .75}, {"Reverb", 0}}), {0}), true);
        add("A10_StackClassic", "Bajo Classic", am, FxKind::BassStack, "#5f6b78", sw(K({{"Ganancia", .45}, {"Ultra Hi", 0}, {"Ultra Lo", 0}, {"Graves", .6}, {"Medios", .45}, {"Frec.", .4}, {"Agudos", .45}, {"Máster", .7}}), {1, 2}), true);
        add("A11_StackAural", "Bajo Aural", am, FxKind::BassAural, "#8c4a45", K({{"Ganancia", .45}, {"Realce", .5}, {"Graves", .6}, {"Agudos", .5}, {"Nivel 1", .5}, {"Frec. 1", .5}, {"Nivel 2", .5}, {"Frec. 2", .5}, {"Nivel 3", .5}, {"Frec. 3", .5}, {"Nivel 4", .5}, {"Frec. 4", .5}, {"Volumen", .6}}), true);
        add("E03_OverdriveScreamer", "Screamer", di, FxKind::Overdrive, "#3fa877", K({{"Drive", .5}, {"Tono", .5}, {"Nivel", .65}}));
        add("E13_FuzzPi", "Fuzz Pi", di, FxKind::Fuzz, "#c2453d", K({{"Volumen", .6}, {"Tono", .5}, {"Sustain", .6}}));
        add("E15_ChorusEnsemble", "Chorus Ensemble", mo, FxKind::Ensemble, "#4d7fc0", K({{"Intensidad", .5}, {"Profundidad", .5}, {"Velocidad", .4}}));
        add("M13_ModulationDigitalChorus", "Chorus digital", mo, FxKind::Chorus, "#d2617d", K({{"Velocidad", .3}, {"Profundidad", .5}, {"Color", .5}, {"Nivel", .6}}));
        add("T_Flanger", "Flanger", mo, FxKind::Flanger, "#7e5bb5", K({{"Velocidad", .3}, {"Profundidad", .6}, {"Resonancia", .5}, {"Nivel", .7}}));
        add("T_Phaser", "Phaser", mo, FxKind::Phaser, "#e08a4a", K({{"Profundidad", .7}, {"Velocidad", .35}, {"Nivel", .8}, {"Resonancia", .3}}));
        add("T_Tremolo", "Trémolo", mo, FxKind::Tremolo, "#8d6f6a", K({{"Velocidad", .55}, {"Intensidad", .5}}));
        add("T_Vibrato", "Vibrato", mo, FxKind::Vibrato, "#3aa0c8", K({{"Velocidad", .5}, {"Profundidad", .4}, {"Nivel", 1}}));
        add("T_Rotary", "Leslie", mo, FxKind::Rotary, "#8a4f43", sw(K({{"Rápido", 0}, {"Velocidad", .5}, {"Profundidad", .7}, {"Drive", .2}, {"Nivel", .7}}), {0}));
        add("T_Delay", "Delay digital", es, FxKind::Delay, "#dd7a4c", sw(K({{"Tiempo", .4}, {"Repeticiones", .35}, {"Mezcla", .3}, {"A tempo", 1}}), {3}));
        add("T_TapeDelay", "Delay de cinta", es, FxKind::TapeDelay, "#a58fa0", sw(K({{"Tiempo", .4}, {"Repeticiones", .4}, {"Mezcla", .3}, {"A tempo", 1}}), {3}));
        add("E25_ReverbSpring", "Reverb de resortes", es, FxKind::Spring, "#93b545", K({{"Tiempo", .6}, {"Nivel", .25}}));
        const auto rv = K({{"Directo", 1}, {"Reverb", .35}, {"Tiempo", .4}, {"Color", .5}, {"Caída", .2}});
        add("M04_StudioReverbRoomAmbience", "Ambiente", es, FxKind::Ambience, "#4a6a9c", rv); add("M03_StudioReverbRoomStudioA", "Estudio", es, FxKind::Studio, "#4a6a9c", rv); add("M05_StudioReverbPlatePercussive", "Placa", es, FxKind::Plate, "#4a6a9c", rv);
        add("M02_StudioReverbHallSmallTheater", "Teatro", es, FxKind::Theater, "#4a6a9c", K({{"Directo", 1}, {"Reverb", .3}, {"Tiempo", .4}, {"Tamaño", .5}, {"Color", .6}})); add("M01_StudioReverbHallConcertHall", "Sala de conciertos", es, FxKind::Hall, "#4a6a9c", K({{"Directo", 1}, {"Reverb", .3}, {"Tiempo", .4}, {"Tamaño", .5}, {"Color", .6}, {"Retardo", 0}}));
        add("E27_CompressorSorr", "Compresor", dy, FxKind::Sustainer, "#a9adb3", K({{"Sustain", .4}, {"Nivel", .6}})); add("M07_DynamicClassicDynamic", "Nivelador", dy, FxKind::Leveler, "#79756f", K({{"Ganancia", .5}, {"Ratio", .25}, {"Nivel", .5}}));
        add("M06_DynamicAnalogDynamic", "Compresor de estudio", dy, FxKind::Dynamics, "#6d6a78", K({{"Puerta", 0}, {"Ratio p.", 0}, {"Salida", .55}, {"Límite", .05}, {"Umbral", .4}, {"Ratio", .4}, {"Ataque", .5}, {"Relajación", .5}}));
        auto e7 = bands({"100", "200", "400", "800", "1,6k", "3,2k", "6,4k", "Nivel"}); add("E30_EqGEq", "EQ de guitarra", eq, FxKind::Eq7, "#c9c7a6", e7); add("E31_EqBEq", "EQ de bajo", eq, FxKind::BassEq7, "#b9bcc0", bands({"50", "120", "400", "500", "800", "4,5k", "10k", "Nivel"}));
        auto g = [&](std::initializer_list<const char *> l) { auto p = sw(K({{"Corte graves", 0}, {"±15 dB", 0}, {"Entrada", .5}}), {0, 1}); return p + bands(l); }; add("M08_GraphicEQ10Band", "EQ de 10 bandas", eq, FxKind::Eq10, "#5a5a5e", g({"32", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"})); add("M09_GraphicEQ15Band", "EQ de 15 bandas", eq, FxKind::Eq15, "#5a5a5e", g({"32", "40", "63", "100", "160", "250", "400", "630", "1k", "1,6k", "2,5k", "4k", "6,3k", "10k", "16k"}));
        add("E37_WahBaby", "Wah", fi, FxKind::Wah, "#55575c", K({{"Pedal", .5}})); add("T_AutoWah", "Auto wah", fi, FxKind::AutoWah, "#7a5cb0", K({{"Sensibilidad", .5}, {"Rango", .7}, {"Inicio", .2}})); add("T_Octaver", "Octavador", fi, FxKind::Octaver, "#c65a58", K({{"−2 oct.", 0}, {"Directo", .8}, {"−1 oct.", .6}})); add("I01_VolumeAndPan", "Volumen", fi, FxKind::Volume, "#77797e", K({{"Volumen", .76}, {"Paneo", .5}}));
        return r;
    }();
    return c;
}
FxDef fxDef(const QString &id) {
    for (auto &d : fxCatalog()) if (d.id == id) return d;
    // Otros efectos de Guitar Pro: el nombre dice de qué tipo son. Se procesan con el más parecido y se guardan sin cambios.
    static const QList<QPair<QString, QString>> like{{"Bass", "A10_StackClassic"}, {"Rotary", "T_Rotary"}, {"Speaker", "T_Rotary"}, {"Tweed", "A05_StackBritishVintage"}, {"Combo", "A01_ComboTop30"}, {"Stack", "A06_StackBritishStack"}, {"Light", "A06_StackBritishStack"}, {"Overdrive", "E03_OverdriveScreamer"}, {"Distortion", "E03_OverdriveScreamer"}, {"Fuzz", "E13_FuzzPi"}, {"Chorus", "E15_ChorusEnsemble"}, {"Flanger", "T_Flanger"}, {"Phaser", "T_Phaser"}, {"Tremolo", "T_Tremolo"}, {"Vibrato", "T_Vibrato"}, {"Tape", "T_TapeDelay"}, {"Delay", "T_Delay"}, {"Comp", "E27_CompressorSorr"}, {"Auto", "T_AutoWah"}, {"Wah", "E37_WahBaby"}, {"Octav", "T_Octaver"}, {"Volume", "I01_VolumeAndPan"}};
    FxDef d; for (auto &x : like) if (id.contains(x.first, Qt::CaseInsensitive)) { d = fxDef(x.second); break; }
    d.id = id; d.own = false; d.name = id.section('_', 1); for (int i = d.name.size() - 1; i > 0; --i) if (d.name[i].isUpper() && d.name[i - 1].isLower()) d.name.insert(i, ' '); if (d.group.isEmpty()) { d.group = "Otros"; d.color = QColor("#777777"); } return d;
}
Fx makeFx(const QString &id) { Fx f; f.id = id; for (auto &p : fxDef(id).params) f.p << p.def; return f; }
bool fxDirty(const QList<Fx> &c) { for (auto &f : c) if (f.on) { const auto k = fxDef(f.id).kind; if (k == FxKind::Overdrive || k == FxKind::Fuzz || k == FxKind::Vintage || (k == FxKind::Stack && val(f.p, 0, 1) > .5)) return true; } return false; }

static Fx fx(const char *id, QList<double> p) { Fx f; f.id = id; f.p = std::move(p); return f; }
const QList<FxPreset> &fxPresets() {
    static const QList<FxPreset> l{
        {"Limpio", {fx("A02_ComboAmericanClean", {.68, .5, .5, .55, .18, 0, 0}), fx("E30_EqGEq", {.5, .5, .5, .5, .5, .5, .5, .5})}},
        {"Limpio con chorus", {fx("E27_CompressorSorr", {.3, .6}), fx("A02_ComboAmericanClean", {.66, .5, .48, .58, .2, 0, 0}), fx("E15_ChorusEnsemble", {.55, .5, .3})}},
        {"Limpio con Leslie", {fx("A02_ComboAmericanClean", {.68, .55, .5, .5, .15, 0, 0}), fx("T_Rotary", {0, .5, .7, .2, .7})}},
        {"Crunch", {fx("A05_StackBritishVintage", {.55, .6, .55, .55, .6}), fx("E30_EqGEq", {.5, .5, .5, .5, .5, .5, .5, .5})}},
        {"Blues", {fx("E03_OverdriveScreamer", {.4, .5, .65}), fx("A01_ComboTop30", {.6, .5, .4, .5, .3, .25, 0, 0})}},
        {"Rock", {fx("E03_OverdriveScreamer", {.3, .55, .75}), fx("A05_StackBritishVintage", {.55, .6, .55, .75, .6}), fx("E30_EqGEq", {.5, .5, .5, .5, .5, .5, .5, .5})}},
        {"Metal", {fx("E03_OverdriveScreamer", {.2, .65, .8}), fx("A06_StackBritishStack", {1, .9, .62, .4, .68, .6, .75, 0}), fx("E30_EqGEq", {.45, .5, .42, .45, .5, .55, .5, .5})}},
        {"Solo", {fx("E03_OverdriveScreamer", {.45, .55, .75}), fx("A06_StackBritishStack", {1, .85, .55, .65, .55, .5, .78, .2}), fx("T_Delay", {.6, .3, .28, 1}), fx("M02_StudioReverbHallSmallTheater", {1, .2, .4, .5, .6})}},
        {"Fuzz setentero", {fx("E13_FuzzPi", {.6, .5, .65}), fx("A02_ComboAmericanClean", {.6, .5, .55, .5, .2, 0, 0})}},
        {"Acústica natural", {fx("M07_DynamicClassicDynamic", {.5, .23, .5}), fx("M04_StudioReverbRoomAmbience", {1, .3, .4, .5, .2})}},
        {"Bajo redondo", {fx("A10_StackClassic", {.42, 0, 0, .6, .45, .4, .4, .7}), fx("M07_DynamicClassicDynamic", {.5, .3, .5})}},
        {"Bajo con garra", {fx("E27_CompressorSorr", {.4, .6}), fx("A10_StackClassic", {.8, 1, 0, .6, .55, .5, .6, .7})}},
        {"Sala grande", {fx("M01_StudioReverbHallConcertHall", {1, .35, .45, .6, .6, .1})}}};
    return l;
}
QList<Fx> defaultChain(int pr, bool perc) {
    auto named = [](const char *n) { for (auto &p : fxPresets()) if (p.name == n) return p.chain; return QList<Fx>{}; };
    if (perc) return {fx("M06_DynamicAnalogDynamic", {0, 0, .55, .05, .3, .3, .5, .4}), fx("M04_StudioReverbRoomAmbience", {1, .22, .4, .5, .2})};
    if (pr == 24 || pr == 25) return named("Acústica natural"); if (pr >= 26 && pr <= 28) return named("Limpio"); if (pr == 29) return named("Rock"); if (pr == 30) return named("Metal"); if (pr >= 32 && pr <= 39) return named("Bajo redondo");
    return {fx("M04_StudioReverbRoomAmbience", {1, .3, .4, .5, .2})};
}
const QList<EqPreset> &eqPresets() {
    static const QList<EqPreset> l{{"Plano", {.5, .5, .5, .5, .5, .5, .5, .5, .5}}, {"Guitarra acústica", {.45, .42, .4, .5, .5, .5, .56, .5, .6}}, {"Guitarra con distorsión", {.38, .44, .45, .55, .6, .5, .54, .35, .48}}, {"Bajo", {.58, .44, .6, .52, .45, .5, .5, .5, .42}}, {"Batería", {.58, .42, .55, .5, .5, .5, .55, .5, .58}}, {"Voz", {.3, .44, .5, .55, .7, .5, .57, .5, .56}}, {"Piano", {.48, .45, .45, .5, .5, .5, .54, .5, .56}}};
    return l;
}

std::unique_ptr<FxUnit> makeUnit(const Fx &f) {
    const auto k = fxDef(f.id).kind; std::unique_ptr<FxUnit> u;
    switch (k) {
        case FxKind::Combo: case FxKind::CleanCombo: case FxKind::Vintage: case FxKind::Stack: case FxKind::BassStack: case FxKind::BassAural: u = std::make_unique<Amp>(k); break;
        case FxKind::Overdrive: case FxKind::Fuzz: u = std::make_unique<Drive>(k == FxKind::Fuzz); break; case FxKind::Ensemble: case FxKind::Chorus: u = std::make_unique<Chorus>(k == FxKind::Ensemble); break;
        case FxKind::Flanger: u = std::make_unique<Flanger>(); break; case FxKind::Phaser: u = std::make_unique<Phaser>(); break; case FxKind::Tremolo: u = std::make_unique<Tremolo>(); break; case FxKind::Vibrato: u = std::make_unique<Vibrato>(); break; case FxKind::Rotary: u = std::make_unique<Rotary>(); break;
        case FxKind::Delay: case FxKind::TapeDelay: u = std::make_unique<Delay>(k == FxKind::TapeDelay); break; case FxKind::Spring: case FxKind::Hall: case FxKind::Theater: case FxKind::Studio: case FxKind::Ambience: case FxKind::Plate: u = std::make_unique<Reverb>(k); break;
        case FxKind::Sustainer: case FxKind::Leveler: case FxKind::Dynamics: u = std::make_unique<Compressor>(k); break; case FxKind::Eq7: case FxKind::BassEq7: case FxKind::Eq10: case FxKind::Eq15: u = std::make_unique<Graphic>(k); break;
        case FxKind::Wah: case FxKind::AutoWah: u = std::make_unique<Wah>(k == FxKind::AutoWah); break; case FxKind::Octaver: u = std::make_unique<Octaver>(); break; case FxKind::Volume: u = std::make_unique<Volume>(); break; case FxKind::None: return nullptr;
    }
    // Un efecto distinto pero parecido puede tener otras perillas: ahí se usan los valores iniciales.
    const auto def = fxDef(f.id); u->set(f.p.size() >= def.params.size() ? f.p : makeFx(f.id).p); return u;
}
std::unique_ptr<FxUnit> makeTrackEq() { return std::make_unique<TrackEq>(); }
std::unique_ptr<FxUnit> makeStyleTone(const QString &s) { return s == "StringedFinger" ? std::make_unique<Tone>(2400, -3.5) : s == "StringedFingerPicking" ? std::make_unique<Tone>(2800, -1.5) : s == "BassSlap" ? std::make_unique<Tone>(2500, 4) : nullptr; }
std::unique_ptr<FxUnit> makeAudioFilter(int k) { return k >= 0 && k < 6 ? std::make_unique<AudioFilter>(k) : nullptr; }
std::vector<double> trackEqCurve(const QList<double> &v, const std::vector<double> &hz) { const auto b = eqBands(v); std::vector<double> r; for (double f : hz) { double g = 1; for (auto &x : b) g *= x.magnitude(f); r.push_back(20 * std::log10(std::max(g, 1e-6))); } return r; }

FxChain::FxChain(const QList<Fx> &c) { for (auto &f : c) m_slots.push_back({f.id, f.on, f.p, makeUnit(f)}); }
bool FxChain::matches(const QList<Fx> &c) const { if (size_t(c.size()) != m_slots.size()) return false; for (int i = 0; i < c.size(); ++i) if (c[i].id != m_slots[i].id) return false; return true; }
void FxChain::update(const QList<Fx> &c) { for (int i = 0; i < c.size(); ++i) { auto &s = m_slots[i]; s.on = c[i].on; if (s.p != c[i].p) { s.p = c[i].p; if (s.u && s.p.size() >= fxDef(s.id).params.size()) s.u->set(s.p); } } }
void FxChain::tempo(double q) { for (auto &s : m_slots) if (s.u) s.u->tempo(q); }
void FxChain::run(float *l, float *r, int n) {
    float pk = 0; for (int i = 0; i < n; ++i) pk = std::max(pk, std::max(std::abs(l[i]), std::abs(r[i]))); if (pk < 1e-6f && m_quiet > kRate) { std::fill(l, l + n, 0.f); std::fill(r, r + n, 0.f); return; }
#if defined(__SSE__)
    const unsigned csr = _mm_getcsr(); _mm_setcsr(csr | 0x8040);  // evita números denormales, que frenan el procesador
#endif
    for (auto &s : m_slots) if (s.on && s.u) s.u->run(l, r, n);
#if defined(__SSE__)
    _mm_setcsr(csr);
#endif
    float out = 0; for (int i = 0; i < n; ++i) { if (!std::isfinite(l[i])) l[i] = 0; if (!std::isfinite(r[i])) r[i] = 0; out = std::max(out, std::max(std::abs(l[i]), std::abs(r[i]))); } m_quiet = pk < 1e-6f && out < 1e-5f ? m_quiet + n : 0;
}
