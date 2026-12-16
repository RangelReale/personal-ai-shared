#include "GitHub.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

GitHub::GitHub(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_endpoint(QStringLiteral("https://api.github.com/graphql"))
{
}

void GitHub::setEndpoint(const QUrl &endpoint)
{
    m_endpoint = endpoint;
}

QByteArray GitHub::userAgent()
{
    const QString version = QCoreApplication::applicationVersion();
    return QStringLiteral("rrapps/%1").arg(version.isEmpty() ? QStringLiteral("0") : version).toUtf8();
}

QNetworkRequest GitHub::request(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);
    return request;
}

void GitHub::query(const QString &token, const QString &query, const QJsonObject &variables,
                   DataCallback callback)
{
    if (token.isEmpty()) {
        callback({}, tr("no GitHub token"));
        return;
    }
    QNetworkRequest req = request(m_endpoint);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    // GitHub's API never redirects; a redirect must not carry the token elsewhere.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(30000);
    const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("query"), query},
                                                      {QStringLiteral("variables"), variables}})
                                .toJson(QJsonDocument::Compact);
    QNetworkReply *reply = m_network->post(req, body);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        if (status == 401) {
            callback({}, tr("GitHub refused the token (401)"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError && status < 400) {
            callback({}, reply->errorString());
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
        if (!doc.isObject()) {
            callback({}, status >= 400 ? tr("HTTP %1").arg(status)
                                       : tr("bad response: %1").arg(parseError.errorString()));
            return;
        }
        const QJsonObject root = doc.object();
        const QJsonArray errors = root.value(QStringLiteral("errors")).toArray();
        if (!errors.isEmpty() || status >= 400) {
            QString message = errors.isEmpty()
                                  ? root.value(QStringLiteral("message")).toString()
                                  : errors.first().toObject().value(QStringLiteral("message")).toString();
            if (message.isEmpty())
                message = tr("HTTP %1").arg(status);
            // Partial data (one inaccessible repository, say) is still worth showing.
            if (root.value(QStringLiteral("data")).isObject() && status < 400) {
                callback(root.value(QStringLiteral("data")).toObject(), message);
                return;
            }
            callback({}, message);
            return;
        }
        callback(root.value(QStringLiteral("data")).toObject(), {});
    });
}

void GitHub::rest(const QString &token, const QString &path, const QByteArray &accept,
                  qint64 maxSize, BytesCallback callback)
{
    QNetworkRequest req = request(QUrl(m_restBase.toString() + path));
    req.setRawHeader("Accept", accept);
    req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    if (!token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    // A redirect must not carry the token to another host.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply *reply = m_network->get(req);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply, maxSize](qint64 received, qint64) {
        if (received > maxSize)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
            callback({}, status >= 300 ? tr("HTTP %1").arg(status) : reply->errorString());
            return;
        }
        callback(reply->readAll(), {});
    });
}

void GitHub::releaseAssetUrl(const QString &token, const QString &owner, const QString &repo,
                             const QString &tag, const QString &assetName, UrlCallback callback)
{
    static const QString q = QStringLiteral(
        "query($owner:String!,$name:String!,$tag:String!,$asset:String!){"
        "repository(owner:$owner,name:$name){release(tagName:$tag){"
        "releaseAssets(first:1,name:$asset){nodes{url}}}}}");
    const QJsonObject vars{{QStringLiteral("owner"), owner},
                           {QStringLiteral("name"), repo},
                           {QStringLiteral("tag"), tag},
                           {QStringLiteral("asset"), assetName}};
    query(token, q, vars, [callback, assetName](const QJsonObject &data, const QString &error) {
        const QJsonArray nodes = data.value(QStringLiteral("repository"))
                                     .toObject()
                                     .value(QStringLiteral("release"))
                                     .toObject()
                                     .value(QStringLiteral("releaseAssets"))
                                     .toObject()
                                     .value(QStringLiteral("nodes"))
                                     .toArray();
        const QUrl url(nodes.first().toObject().value(QStringLiteral("url")).toString());
        if (url.isValid() && !url.isEmpty()) {
            callback(url, {});
            return;
        }
        callback({}, error.isEmpty() ? tr("the release has no %1").arg(assetName) : error);
    });
}
