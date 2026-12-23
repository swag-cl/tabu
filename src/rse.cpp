#include "rse.h"
#include "freebanks.h"
#include "platform.h"
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>

static const int kVel[8] = {28, 40, 53, 66, 80, 96, 110, 124}, kTop[8] = {34, 46, 59, 73, 88, 103, 117, 127};  // las mismas intensidades que usa la reproducción
static const QStringList kDyn{"ppp", "pp", "p", "mp", "mf", "f", "ff", "fff"};
using Ini = QMap<QString, QList<QPair<QString, QString>>>;
static Ini readIni(const QString &p) {
    Ini r; QFile f(p); if (!f.open(QIODevice::ReadOnly)) return r; QString sec; for (auto &raw : QString::fromLatin1(f.read(1 << 20)).split('\n')) { const QString l = raw.trimmed(); if (l.startsWith('[') && l.endsWith(']')) sec = l.mid(1, l.size() - 2).toUpper(); else if (const int i = l.indexOf('='); i > 0) r[sec] << qMakePair(l.left(i).trimmed(), l.mid(i + 1).trimmed()); } return r;
}
static QString value(const Ini &i, const QString &sec, const QString &k) { for (auto &x : i.value(sec)) if (!x.first.compare(k, Qt::CaseInsensitive)) return x.second; return {}; }

QString rseDir() { const QString e = qEnvironmentVariable("TABU_RSE"); return e.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/rse" : e; }
const QList<RseBank> &rseBanks(bool reload) {
    static QList<RseBank> l; static bool done = false; if (done && !reload) return l; done = true; l.clear(); static const QRegularExpression re("^(\\d{3})_(\\d)_\\d{3}$"); const QDir d(rseDir());
    for (auto &f : d.entryInfoList({"*.fsb"}, QDir::Files, QDir::Name)) { const auto m = re.match(f.completeBaseName()); const QString ini = f.path() + "/" + f.completeBaseName() + ".ini"; if (!m.hasMatch() || !QFile::exists(ini)) continue; RseBank b; b.id = f.completeBaseName(); b.fsb = f.filePath(); b.program = m.captured(1).toInt(); b.drum = b.program == 128; if (b.program > 128) continue; const Ini i = readIni(ini); b.name = value(i, "INFO", "name"); if (b.name.isEmpty()) b.name = b.id; if (b.program == 34) b.name += " con púa"; if (b.program == 36) b.name += " con slap"; for (auto &x : value(i, "INSTRUMENT", "conx").split(';', Qt::SkipEmptyParts)) b.also << x.toInt();
        QMap<int, int> low; for (auto &x : i.value("REGION")) if (const auto p = x.first.split('_'); p.size() == 3 && p[1] == "8") { const int s = p[0].toInt(), n = p[2].toInt(); if (s >= 1 && s <= 12) low[s] = low.contains(s) ? qMin(low[s], n) : n; } b.opens = low.values(); if (b.opens.size() * RseArts > 127) continue; l << b; }
    for (auto &f : freeBanks()) if (f.installed()) { RseBank b; b.id = "libre-" + f.id; b.name = f.name; b.program = f.program; b.also = f.also; b.drum = f.program == 128; b.sf2 = f.path(); b.db = f.db; l << b; }
    return l;
}
const RseBank *rseFind(const QString &id) { for (auto &b : rseBanks()) if (b.id == id) return &b; return nullptr; }
bool RseBank::has(int key) const { return !drum || sf2.isEmpty() || freeDrumKeys().contains(key); }
int RseBank::preset(int pitch, int art) const { if (!sf2.isEmpty() && program < 24) return 0; int s = 0; for (int i = 1; i < opens.size(); ++i) if (std::abs(opens[i] - pitch) < std::abs(opens[s] - pitch)) s = i; return s * RseArts + qBound(0, art, RseArts - 1); }
const RseBank *rseFor(const Sound &s, bool perc, const QString &style) {
    if (s.bank == "gm") return nullptr; if (!s.bank.isEmpty()) if (auto *b = rseFind(s.bank); b && b->drum == perc) return b;
    static const QMap<int, QStringList> pref{{24, {"024_1_001"}}, {25, {"025_1_001"}}, {27, {"027_1_001"}}, {28, {"027_1_001"}}, {29, {"027_1_002"}}, {30, {"027_1_002"}}, {33, {"033_2_004", "033_1_001"}}, {128, {"128_0_001"}}};
    int p = perc ? 128 : s.program; if (!perc && style == "BassSlap" && p >= 33 && p <= 34) p = 36; for (auto &id : pref.value(p)) if (auto *b = rseFind(id)) return b; for (auto &b : rseBanks()) if (b.program == p || b.also.contains(p) || (p == 28 && b.program == 27)) return &b; return nullptr;
}

// ---------- FSB3 ----------
struct Smp { QString name; int layer = 0, string = 0, note = 60; QByteArray pcm; };
static QList<Smp> readFsb(const QString &path, QString *err) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly) || f.size() > 512LL << 20) { *err = "No pude leer " + path; return {}; } const QByteArray d = f.readAll(); const char *c = d.constData(); auto u32 = [&](qint64 o) { return qFromLittleEndian<quint32>(c + o); }; auto u16 = [&](qint64 o) { return qFromLittleEndian<quint16>(c + o); };
    if (d.size() < 24 || !d.startsWith("FSB3")) { *err = QFileInfo(path).fileName() + " no es un banco FSB3."; return {}; } const quint32 n = u32(4); const qint64 hs = u32(8); qint64 o = 24, pos = 24 + hs; QList<Smp> r; if (n > 20000 || pos > d.size()) { *err = QFileInfo(path).fileName() + " está dañado."; return {}; }
    for (quint32 i = 0; i < n && o + 64 <= 24 + hs; ++i) { const int sz = u16(o); const qint64 len = u32(o + 32), bytes = u32(o + 36); const quint32 mode = u32(o + 48); if (sz < 64 || pos + bytes > d.size()) { *err = QFileInfo(path).fileName() + " está incompleto."; return {}; } if (!(mode & 0x10) || u16(o + 62) != 1) { *err = QFileInfo(path).fileName() + " usa un formato de audio que no conozco."; return {}; }
        Smp s; s.name = QString::fromLatin1(d.mid(o + 2, 30)).section(QChar(0), 0, 0).section('.', 0, 0); const auto p = s.name.split('_'); if (p.size() >= 2) { s.note = p.last().toInt(); s.layer = p[p.size() - 2].toInt(); s.string = p.size() > 2 ? p[0].toInt() : 0; s.pcm = d.mid(pos, qMin(bytes, len * 2) & ~1LL); if (s.pcm.size() >= 256 && s.note >= 0 && s.note < 128) r << s; } pos += bytes; o += sz; }
    if (r.isEmpty()) *err = QFileInfo(path).fileName() + " no trae sonidos."; return r;
}

// ---------- SoundFont ----------
enum Gen { StartOffset = 0, Pan = 17, Attack = 34, Release = 38, Inst = 41, KeyRange = 43, VelRange = 44, Attenuation = 48, Coarse = 51, Fine = 52, SampleId = 53, ScaleTuning = 56, Exclusive = 57, RootKey = 58 };
struct Zone { QList<QPair<int, int>> g; };
struct Prog { int preset; QList<Zone> z; int attack, release; };
static int cb(double db) { return qBound(0, qRound(db * 10 / .4), 1440); }  // FluidSynth aplica solo el 40 % de este valor
static bool writeSf2(const QString &out, const QString &name, const QList<Smp> &sm, const QList<Prog> &pr, QString *err) {
    auto chunk = [](const char *id, const QByteArray &d) { QByteArray r(id, 4); quint32 n = qToLittleEndian(quint32(d.size())); r.append(reinterpret_cast<char *>(&n), 4); r += d; if (d.size() & 1) r += '\0'; return r; }; auto w = [](QByteArray &b, int v) { b += char(v & 255); b += char(v >> 8 & 255); }; auto dw = [](QByteArray &b, quint32 v) { for (int i = 0; i < 4; ++i) b += char(v >> 8 * i & 255); }; auto nm = [](const QString &s) { return s.toLatin1().left(19).leftJustified(20, '\0'); };
    QByteArray smpl, shdr, phdr, pbag, pgen, inst, ibag, imod, igen; qsizetype total = 0; for (auto &s : sm) total += s.pcm.size() + 92; smpl.reserve(total);
    for (auto &s : sm) { const quint32 a = smpl.size() / 2, n = s.pcm.size() / 2; smpl += s.pcm; smpl += QByteArray(92, '\0'); shdr += nm(s.name); dw(shdr, a); dw(shdr, a + n); dw(shdr, a + 8); dw(shdr, a + n - 8); dw(shdr, 44100); shdr += char(s.note); shdr += '\0'; w(shdr, 0); w(shdr, 1); } shdr += nm("EOS") + QByteArray(26, '\0');
    int mods = 0; for (int i = 0; i < pr.size(); ++i) { const QString pn = QString("p%1").arg(pr[i].preset); phdr += nm(pn); w(phdr, pr[i].preset); w(phdr, 0); w(phdr, i); dw(phdr, 0); dw(phdr, 0); dw(phdr, 0); w(pbag, pgen.size() / 4); w(pbag, 0); w(pgen, Inst); w(pgen, i);
        inst += nm(pn); w(inst, ibag.size() / 4); w(ibag, igen.size() / 4); w(ibag, mods); w(igen, Attack); w(igen, pr[i].attack); w(igen, Release); w(igen, pr[i].release); w(imod, 0x0502); w(imod, Attenuation); w(imod, 240); w(imod, 0); w(imod, 0); ++mods;  // la intensidad ya viene grabada: la velocidad pesa la cuarta parte
        for (auto &z : pr[i].z) { w(ibag, igen.size() / 4); w(ibag, mods); for (auto &g : z.g) { w(igen, g.first); w(igen, g.second); } } }
    phdr += nm("EOP"); w(phdr, 0); w(phdr, 0); w(phdr, pr.size()); phdr += QByteArray(12, '\0'); w(pbag, pgen.size() / 4); w(pbag, 0); pgen += QByteArray(4, '\0'); inst += nm("EOI"); w(inst, ibag.size() / 4); w(ibag, igen.size() / 4); w(ibag, mods); imod += QByteArray(10, '\0'); igen += QByteArray(4, '\0'); if (ibag.size() / 4 > 65535 || igen.size() / 4 > 65535) { *err = "El banco tiene demasiadas zonas."; return false; }
    QByteArray ver; w(ver, 2); w(ver, 1); const QByteArray info = "INFO" + chunk("ifil", ver) + chunk("isng", QByteArray("EMU8000\0", 8)) + chunk("INAM", name.toLatin1().left(200) + QByteArray(name.left(200).size() % 2 ? 1 : 2, '\0')); const QByteArray pdta = "pdta" + chunk("phdr", phdr) + chunk("pbag", pbag) + chunk("pmod", QByteArray(10, '\0')) + chunk("pgen", pgen) + chunk("inst", inst) + chunk("ibag", ibag) + chunk("imod", imod) + chunk("igen", igen) + chunk("shdr", shdr);
    QByteArray head = "sfbk" + chunk("LIST", info), sd = "sdta"; sd += chunk("smpl", smpl); smpl.clear(); head += chunk("LIST", sd); head += chunk("LIST", pdta); QSaveFile f(out); if (!f.open(QIODevice::WriteOnly)) { *err = f.errorString(); return false; } const QByteArray all = chunk("RIFF", head); if (f.write(all) != all.size() || !f.commit()) { *err = f.errorString(); return false; } return true;
}
struct Level { int layer; double gain; };
static Level level(const Ini &ini, const QString &k, int def) { const auto p = value(ini, "VOLUME", k).split('*'); if (p.size() != 2) return {def, 1}; const int d = kDyn.indexOf(p[0]); return {d >= 0 ? d + 1 : p[0] == "pm" ? 9 : p[0] == "x" ? 10 : p[0] == "h" ? 11 : def, qBound(.01, p[1].toDouble(), 4.0)}; }

QString rseSoundfont(const RseBank &b, QString *err) {
    if (!b.sf2.isEmpty()) return b.sf2;
    const QFileInfo fi(b.fsb), ii(fi.path() + "/" + b.id + ".ini"); const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/rse"; const QString out = QString("%1/%2-v2-%3-%4.sf2").arg(dir, b.id).arg(fi.size() + ii.size(), 0, 36).arg(qMax(fi.lastModified(), ii.lastModified()).toSecsSinceEpoch(), 0, 36); if (QFile::exists(out)) return out; if (!QDir().mkpath(dir)) { *err = "No pude crear " + dir; return {}; }
    const Ini ini = readIni(ii.filePath()); const QList<Smp> sm = readFsb(b.fsb, err); if (sm.isEmpty()) return {}; QMap<int, Level> dyn; double top = 0; for (int i = 0; i < 8; ++i) { dyn[i] = level(ini, kDyn[i], i + 1); top = qMax(top, dyn[i].gain); } QList<Prog> pr;
    auto find = [&](int string, int layer) { QList<int> r; for (int i = 0; i < sm.size(); ++i) if (sm[i].string == string && sm[i].layer == layer) r << i; std::sort(r.begin(), r.end(), [&](int x, int y) { return sm[x].note < sm[y].note; }); return r; };
    auto db = [&](int d, double gain) { return 20 * std::log10(top / gain) + 10 * std::log10(kVel[d] / 127.0); };  // descuenta lo que ya baja por velocidad
    if (b.drum) {
        Prog p{0, {}, -12000, 4300}; const auto &rn = ini.value("RANDOM"); auto num = [&](int key, const char *k, double def) { for (auto &x : rn) if (x.first == QString::number(key) + k) return x.second.toDouble(); return def; }; QSet<int> have; for (auto &s : sm) have << s.note; static const QMap<int, int> sub{{28, 39}, {32, 37}, {34, 37}, {86, 41}, {87, 43}, {35, 36}, {53, 51}, {59, 51}};
        for (int key = 27; key <= 87; ++key) { int src = key, smp = int(num(key, "NM", key)); if (!have.contains(smp)) { if (!sub.contains(key)) continue; src = sub[key]; smp = int(num(src, "NM", src)); if (!have.contains(smp)) continue; } const double rate = qBound(8000.0, num(src, "FB", 44100), 96000.0), vb = qBound(.5, num(src, "VB", 5), 10.0) / 10; const int cents = qRound(1200 * std::log2(rate / 44100)), coarse = cents / 100, pan = qBound(-500, qRound(num(src, "PN", 0) * 500), 500);
            for (int d = 0; d < 8; ++d) { int k = -1, best = 99; for (int i = 0; i < sm.size(); ++i) if (sm[i].note == smp && std::abs(sm[i].layer - dyn[d].layer) < best) { best = std::abs(sm[i].layer - dyn[d].layer); k = i; } if (k < 0) continue; Zone z; z.g << qMakePair(int(KeyRange), key | key << 8) << qMakePair(int(VelRange), (d ? kTop[d - 1] + 1 : 0) | kTop[d] << 8) << qMakePair(int(Pan), pan) << qMakePair(int(Attenuation), cb(db(d, dyn[d].gain * vb))) << qMakePair(int(Coarse), coarse) << qMakePair(int(Fine), cents - coarse * 100) << qMakePair(int(ScaleTuning), 0) << qMakePair(int(RootKey), key); if (key == 42 || key == 44 || key == 46) z.g << qMakePair(int(Exclusive), 1); z.g << qMakePair(int(SampleId), k); p.z << z; } }
        pr << p;
    } else {
        const int strings = qMax(1, int(b.opens.size())), skip = qBound(0, value(ini, "OFFSET", "hopo").toInt(), 32767);
        for (int s = 0; s < strings; ++s) for (int art = 0; art < RseArts; ++art) {
            const int str = b.opens.isEmpty() ? 0 : s + 1; Prog p{s * RseArts + art, {}, art == RseHopo ? -8400 : -12000, art == RseDead ? -4800 : -2600}; const bool own = art == RsePalmMute || art == RseDead || art == RseHarmonic; const Level a = art == RsePalmMute ? level(ini, "pm", 9) : art == RseDead ? level(ini, "x", 10) : level(ini, "h", 11); const auto special = own ? find(str, a.layer) : QList<int>{};
            for (int d = 0; d < 8; ++d) {
                QList<int> l = special; double gain = own && !l.isEmpty() ? a.gain * std::pow(dyn[d].gain / top, .6) * top / qMax(.01, dyn[7].gain) : dyn[d].gain; bool harm = art == RseHarmonic && l.size() == 4;  // trastes 4, 5, 7 y 12
                if (l.isEmpty() || (art == RseHarmonic && !harm)) { for (int off = 0; off < 8 && l.isEmpty(); ++off) for (int q : {dyn[d].layer + off, dyn[d].layer - off}) if (q >= 1 && q <= 8 && l.isEmpty()) l = find(str, q); gain = dyn[d].gain; harm = false; } if (l.isEmpty()) continue;
                static const int up[4] = {24, 19, 12, 0}; QList<QPair<int, int>> at; for (int i = 0; i < l.size(); ++i) at << qMakePair(sm[l[i]].note + (harm ? up[i] : 0), l[i]); std::sort(at.begin(), at.end());
                for (int i = 0; i < at.size(); ++i) { const int lo = i ? (at[i - 1].first + at[i].first) / 2 + 1 : 0, hi = i + 1 < at.size() ? (at[i].first + at[i + 1].first) / 2 : 127; if (hi < lo) continue; Zone z; z.g << qMakePair(int(KeyRange), lo | hi << 8) << qMakePair(int(VelRange), (d ? kTop[d - 1] + 1 : 0) | kTop[d] << 8); if (art == RseHopo) z.g << qMakePair(int(StartOffset), qMin(skip, int(sm[at[i].second].pcm.size() / 8))); z.g << qMakePair(int(Attenuation), cb(db(d, gain))) << qMakePair(int(RootKey), qMin(127, at[i].first)) << qMakePair(int(SampleId), at[i].second); p.z << z; } }
            pr << p; }
    }
    for (auto &old : QDir(dir).entryList({b.id + "-*.sf2"}, QDir::Files)) QFile::remove(dir + "/" + old); return writeSf2(out, b.name, sm, pr, err) ? out : QString();
}
double RseBank::trim() const { if (!sf2.isEmpty()) return std::pow(10, db / 20); static const QMap<QString, double> db{{"024_1_001", 6.7}, {"024_1_002", 4.7}, {"025_1_001", 3.5}, {"025_1_002", 3.6}, {"026_1_001", -2.4}, {"027_1_001", 2.8}, {"027_1_002", .2}, {"033_1_001", -3.2}, {"033_2_002", -4.7}, {"033_2_003", -5.1}, {"033_2_004", -7.2}, {"034_2_001", -3.1}, {"036_2_001", -2}, {"128_0_001", 1.3}, {"128_0_002", 2.5}, {"128_0_004", .5}}; return std::pow(10, db.value(id, 0) / 20); }  // medido con prueba-rse

int rseDownload(QString *err) {
    for (auto x : {"innoextract", "curl"}) if (toolPath(x).isEmpty()) { *err = toolMissing(x); return 0; } if (!QDir().mkpath(rseDir())) { *err = "No pude crear " + rseDir(); return 0; }
    QTemporaryDir t(rseDir() + "/.bajar-XXXXXX"); QStringList got; for (auto n : {"RSE_GUITARS.exe", "RSE_BASSES.exe", "RSE_DRUMS.exe"}) { const QString to = t.filePath(n); QProcess q; q.start(toolPath("curl"), {"--fail", "--silent", "--show-error", "--location", "--proto", "=https", "--proto-redir", "=https", "--retry", "2", "--connect-timeout", "20", "--speed-limit", "1000", "--speed-time", "60", "--max-filesize", "600000000", "-o", to, QString("https://downloads.guitar-pro.com/gp5/") + n}); if (!q.waitForStarted() || !q.waitForFinished(-1) || q.exitCode() != 0) { *err = QString("No pude bajar %1: %2").arg(n, QString::fromUtf8(q.readAllStandardError()).trimmed().left(200)); break; } got << to; }
    if (got.isEmpty()) return 0; QString e; const int n = rseImport(got, &e); if (err->isEmpty()) *err = e; return n;
}
static QString title(const QString &ini) { QFile f(ini); if (f.open(QIODevice::ReadOnly)) for (auto &l : QString::fromLatin1(f.readAll()).split('\n')) if (l.trimmed().startsWith("name=", Qt::CaseInsensitive)) return l.trimmed().mid(5).trimmed(); return {}; }
int rseImport(const QStringList &files, QString *err) {
    int n = 0; if (!QDir().mkpath(rseDir())) { *err = "No pude crear " + rseDir(); return 0; }
    auto take = [&](const QString &fsb) { const QFileInfo i(fsb); const QString ini = i.path() + "/" + i.completeBaseName() + ".ini"; static const QRegularExpression re("^\\d{3}_\\d_\\d{3}$"); if (!re.match(i.completeBaseName()).hasMatch() || !QFile::exists(ini)) return; QFile f(fsb); if (!f.open(QIODevice::ReadOnly) || f.read(4) != "FSB3") return; f.close(); QString to = rseDir() + "/" + i.completeBaseName(); if (QFileInfo(to + ".fsb") == i) { ++n; return; }
        // El mismo número puede ser otro banco según el instalador: se reemplaza el del mismo nombre y, si no hay, se usa un número libre.
        const QString kind = i.completeBaseName().left(6), name = title(ini); QString same; for (auto &x : QDir(rseDir()).entryInfoList({kind + "*.ini"}, QDir::Files, QDir::Name)) if (title(x.filePath()) == name) { same = x.path() + "/" + x.completeBaseName(); break; }
        if (!same.isEmpty()) to = same; else for (int k = 1; QFile::exists(to + ".fsb") && k < 1000; ++k) to = rseDir() + "/" + kind + QString::number(k).rightJustified(3, '0');
        for (auto x : {".fsb", ".ini"}) { const QString src = i.path() + "/" + i.completeBaseName() + x; if (QFile::exists(to + x) && !QFile::remove(to + x)) { *err = "No pude reemplazar " + to + x; return; } if (!QFile::copy(src, to + x)) { *err = "No pude copiar " + i.fileName(); return; } } ++n; };
    for (auto &p : files) {
        if (p.endsWith(".fsb", Qt::CaseInsensitive)) { take(p); continue; } const QString exe = toolPath("innoextract"); if (exe.isEmpty()) { *err = toolMissing("innoextract"); break; }
        QTemporaryDir t(rseDir() + "/.importar-XXXXXX"); QProcess q; q.start(exe, {"-s", "-d", t.path(), QFileInfo(p).absoluteFilePath()}); if (!q.waitForFinished(-1) || q.exitStatus() != QProcess::NormalExit || q.exitCode() != 0) { *err = QFileInfo(p).fileName() + ": " + QString::fromUtf8(q.readAllStandardError()).trimmed().left(300); continue; }
        const int was = n; QDirIterator it(t.path(), {"*.fsb"}, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories); while (it.hasNext()) take(it.next()); if (n == was && err->isEmpty()) *err = QFileInfo(p).fileName() + " no trae bancos RSE de Guitar Pro 5.";
    }
    rseBanks(true); return n;
}
