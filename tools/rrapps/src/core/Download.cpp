#include "Download.h"

#include "GitHub.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>

Download::Download(QNetworkAccessManager *network, const QUrl &url, const QString &path,
                   const Expected &expected, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_url(url)
    , m_path(path)
    , m_expected(expected)
{
    m_file.setFileName(path + QStringLiteral(".part"));
}

Download::~Download()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    if (m_file.isOpen()) {
        m_file.close();
        m_file.remove();
    }
}

QString Download::sha256Of(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

void Download::start()
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMetaObject::invokeMethod(this, [this] { finish(tr("cannot write %1: %2").arg(
                                                     QDir::toNativeSeparators(m_file.fileName()),
                                                     m_file.errorString())); },
                                  Qt::QueuedConnection);
        return;
    }
    QNetworkRequest request = GitHub::request(m_url);
    // A large setup on a slow line: no overall limit, only for a stall.
    request.setTransferTimeout(60000);
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        const QByteArray chunk = m_reply->readAll();
        m_received += chunk.size();
        m_hash.addData(chunk);
        if (m_file.write(chunk) != chunk.size()) {
            finish(tr("cannot write %1: %2").arg(QDir::toNativeSeparators(m_file.fileName()),
                                                 m_file.errorString()));
            return;
        }
        if (m_expected.size >= 0 && m_received > m_expected.size)
            finish(tr("the download is larger than update.json says"));
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        emit progress(received, total > 0 ? total : m_expected.size);
    });
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        if (m_done)
            return;
        if (m_reply->error() != QNetworkReply::NoError) {
            finish(m_reply->errorString());
            return;
        }
        const QByteArray rest = m_reply->readAll();
        m_received += rest.size();
        m_hash.addData(rest);
        m_file.write(rest);
        if (!m_file.flush()) {
            finish(m_file.errorString());
            return;
        }
        m_file.close();
        if (m_expected.size >= 0 && m_received != m_expected.size) {
            finish(tr("the download has %1 bytes, update.json says %2")
                       .arg(m_received)
                       .arg(m_expected.size));
            return;
        }
        const QString digest = QString::fromLatin1(m_hash.result().toHex());
        if (!m_expected.sha256.isEmpty()
            && digest.compare(m_expected.sha256, Qt::CaseInsensitive) != 0) {
            finish(tr("the download's SHA-256 does not match update.json"));
            return;
        }
        QFile::remove(m_path);
        if (!m_file.rename(m_path)) {
            finish(tr("cannot rename the download to %1: %2")
                       .arg(QDir::toNativeSeparators(m_path), m_file.errorString()));
            return;
        }
        finish({});
    });
}

void Download::abort()
{
    finish(tr("cancelled"));
}

void Download::finish(const QString &error)
{
    if (m_done)
        return;
    m_done = true;
    if (m_reply) {
        m_reply->disconnect(this);
        if (m_reply->isRunning())
            m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (!error.isEmpty()) {
        m_file.close();
        m_file.remove();
    }
    emit finished(error);
}
