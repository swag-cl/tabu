#include "freebanks.h"
#include "platform.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <lzma.h>
static const char *kUrl = "https://github.com/swag-cl/tabu/releases/download/sonidos-1/";
QString freeDir() { const QString e = qEnvironmentVariable("TABU_LIBRES"); return e.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/libres" : e; }
QString FreeBank::path() const { return freeDir() + "/" + id + ".sf2"; }
bool FreeBank::installed() const { return QFileInfo(path()).size() == disk; }
const QList<int> &freeDrumKeys() { static const QList<int> k{35, 36, 38, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 57, 59}; return k; }
const QList<FreeBank> &freeBanks() {
    static const char *fp = "FreePats";
    static const QList<FreeBank> l{
        {"directa", "Guitarra eléctrica directa", "Distorsión y overdrive, con los amplis de Tabú", fp, "CC0 1.0", 30, {29}, 0.9, 30451836, 112890814, "1e8b02f34259df367ead75d26036cabea6361f54d32bf6197cd7f255229b1fd3", true},
        {"limpia", "Guitarra eléctrica limpia", "Guitarra limpia", fp, "CC0 1.0", 27, {28}, -2.8, 64446988, 226675822, "12aeb0599dc117dbebdeef0fedcb38d0da52c1ce646dffd809cfff3bd972ed88", false},
        {"jazz", "Guitarra de jazz", "Guitarra de jazz", fp, "CC0 1.0", 26, {}, -7.5, 32782888, 213258852, "e38cb45b99c1dfb4404cd212c37f6434f041d259c17751c1af828a4746620a0f", false},
        {"clasica", "Guitarra clásica española", "Guitarra de nylon", fp, "CC0 1.0", 24, {}, -0.4, 7099644, 18455682, "3477b2abe9b18d635a4d0f86e580dd3852c189096e1ac6a07e6d484f5c829c2b", true},
        {"bajo-dedos", "Bajo con dedos", "Bajo eléctrico", "Andrea Biasior, FreePats", "CC0 1.0", 33, {}, -1.4, 1658036, 4220564, "fc9852809ccd0ff3276681fc7a2f5d8911e2b878bbf54d41f348911f30c8022f", true},
        {"bajo-pua", "Bajo con púa", "Bajo eléctrico con púa", "Andrea Biasior, FreePats", "CC0 1.0", 34, {}, 0, 1597120, 3528012, "66b7761fb474a2bac06fde51e93b91d1a870828dcb6e9d32543880de52424db8", true},
        {"bateria", "Batería MuldjordKit", "Batería de rock y metal", "Lars Muldjord, FreePats", "CC BY 4.0", 128, {}, -4.8, 42660024, 167438898, "2872d99a797944966c466f9b04d7c55ee1b2278bdddfd1bce343805c1ded3b63", true},
        {"piano-cola", "Piano de cola Salamander", "Piano de cola", "Alexander Holm, FreePats", "CC BY 3.0", 0, {1}, 0.3, 90218176, 452148980, "33ba6fe4c6969e4d70d8ea362d5062d4db479402961750652f0ccf1b2f318f57", false},
        {"piano-vertical", "Piano vertical", "Piano", "Gonzalo y Roberto, FreePats", "CC0 1.0", 0, {1}, -5.4, 17983544, 56669494, "90c5e37a933771d97ee72216b09ba3e4d9db5dd51583f190c45979e675ea5d42", true},
    };
    return l;
}
bool freeInstall(const FreeBank &b, const QString &xz, QString *err) {
    QFile in(xz); if (!in.open(QIODevice::ReadOnly)) { *err = in.errorString(); return false; } QCryptographicHash h(QCryptographicHash::Sha256); if (!h.addData(&in) || h.result().toHex() != b.sha) { *err = QString("La descarga de «%1» llegó incompleta o alterada.").arg(b.name); return false; } in.seek(0);
    if (!QDir().mkpath(freeDir())) { *err = "No pude crear " + freeDir(); return false; } QSaveFile out(b.path()); if (!out.open(QIODevice::WriteOnly)) { *err = out.errorString(); return false; }
    lzma_stream z = LZMA_STREAM_INIT; if (lzma_stream_decoder(&z, 256ULL << 20, 0) != LZMA_OK) { *err = "No pude preparar la descompresión."; return false; } QByteArray a, o(1 << 20, Qt::Uninitialized); lzma_ret r = LZMA_OK; qint64 total = 0; bool ok = true;
    while (ok && r == LZMA_OK) { if (!z.avail_in) { a = in.read(1 << 20); z.next_in = reinterpret_cast<const uint8_t *>(a.constData()); z.avail_in = size_t(a.size()); } z.next_out = reinterpret_cast<uint8_t *>(o.data()); z.avail_out = size_t(o.size()); r = lzma_code(&z, a.isEmpty() ? LZMA_FINISH : LZMA_RUN); const qint64 n = o.size() - qint64(z.avail_out); total += n; ok = total <= b.disk && out.write(o.constData(), n) == n; }
    lzma_end(&z); if (!ok || r != LZMA_STREAM_END || total != b.disk) { *err = out.error() != QFileDevice::NoError ? out.errorString() : QString("No pude descomprimir «%1».").arg(b.name); out.cancelWriting(); return false; } if (!out.commit()) { *err = out.errorString(); return false; } return true;
}
bool freeDownload(const FreeBank &b, const std::function<bool(double)> &progress, QString *err) {
    const QString curl = toolPath("curl"); if (curl.isEmpty()) { *err = toolMissing("curl"); return false; } if (!QDir().mkpath(freeDir())) { *err = "No pude crear " + freeDir(); return false; }
    QTemporaryDir t(freeDir() + "/.bajar-XXXXXX"); const QString to = t.filePath("a.xz"); QProcess q;
    q.start(curl, {"--fail", "--silent", "--show-error", "--location", "--proto", "=https", "--proto-redir", "=https", "--retry", "2", "--connect-timeout", "20", "--speed-limit", "1000", "--speed-time", "60", "--max-filesize", QString::number(b.size), "-o", to, kUrl + b.id + ".sf2.xz"}); if (!q.waitForStarted()) { *err = toolMissing("curl"); return false; }
    while (!q.waitForFinished(150)) { if (q.state() == QProcess::NotRunning) break; if (!progress(.95 * double(QFileInfo(to).size()) / double(b.size))) { q.kill(); q.waitForFinished(); return false; } }
    if (q.exitStatus() != QProcess::NormalExit || q.exitCode() != 0) { *err = QString("No pude bajar «%1»: %2").arg(b.name, QString::fromUtf8(q.readAllStandardError()).trimmed().left(200)); return false; } progress(.96); return freeInstall(b, to, err);
}
