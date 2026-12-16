#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkRequest;

// GitHub's GraphQL API, read-only. Every call takes the token to send; rrapps never writes.
class GitHub : public QObject
{
    Q_OBJECT

public:
    using DataCallback = std::function<void(const QJsonObject &data, const QString &error)>;
    using UrlCallback = std::function<void(const QUrl &url, const QString &error)>;
    using BytesCallback = std::function<void(const QByteArray &body, const QString &error)>;

    explicit GitHub(QNetworkAccessManager *network, QObject *parent = nullptr);

    // For tests: another endpoint than https://api.github.com/graphql.
    void setEndpoint(const QUrl &endpoint);

    // Runs a query; `callback` gets its data, or an error (network, HTTP, or GraphQL errors).
    void query(const QString &token, const QString &query, const QJsonObject &variables,
               DataCallback callback);

    // GETs https://api.github.com<path> (path and query already encoded) with the token, if
    // any; `callback` gets the body of a 2xx answer no larger than `maxSize`, or an error.
    void rest(const QString &token, const QString &path, const QByteArray &accept,
              qint64 maxSize, BytesCallback callback);

    // A short-lived download link for one asset of a release, which works without a token
    // (needed for private repositories, whose public download links ask for a sign-in).
    void releaseAssetUrl(const QString &token, const QString &owner, const QString &repo,
                         const QString &tag, const QString &assetName, UrlCallback callback);

    // rrapps/<version>, for every request rrapps makes.
    static QByteArray userAgent();
    // A GET with the User-Agent, a 15 s timeout and redirects followed.
    static QNetworkRequest request(const QUrl &url);

private:
    QNetworkAccessManager *m_network;
    QUrl m_endpoint;
    QUrl m_restBase{QStringLiteral("https://api.github.com")};
};
