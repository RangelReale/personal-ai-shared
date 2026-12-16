#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Downloads one release file to `path`, checking its size and SHA-256 from update.json. The
// file is written as <path>.part and renamed only once it checks out, so `path` is never a
// partial or tampered download.
class Download : public QObject
{
    Q_OBJECT

public:
    struct Expected {
        qint64 size = -1;  // -1: not checked
        QString sha256;    // lowercase hex; empty: not checked
    };

    Download(QNetworkAccessManager *network, const QUrl &url, const QString &path,
             const Expected &expected, QObject *parent = nullptr);
    ~Download() override;

    void start();
    void abort();
    QString path() const { return m_path; }

    // The SHA-256 of a file in lowercase hex, or empty when it cannot be read.
    static QString sha256Of(const QString &path);

signals:
    void progress(qint64 received, qint64 total);
    // Exactly once. `error` is empty on success.
    void finished(const QString &error);

private:
    void finish(const QString &error);

    QNetworkAccessManager *m_network;
    QUrl m_url;
    QString m_path;
    Expected m_expected;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QNetworkReply *m_reply = nullptr;
    qint64 m_received = 0;
    bool m_done = false;
};
