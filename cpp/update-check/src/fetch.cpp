#include "fetch.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace shared::update_check {

namespace {
constexpr auto kTooLarge = "shared_update_check_too_large";
}

QNetworkReply* get(QNetworkAccessManager* network, const QUrl& url, const QString& userAgent,
                   std::chrono::milliseconds timeout, qint64 maxSize) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(timeout);

    QNetworkReply* reply = network->get(request);
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                     [reply, maxSize](qint64 received, qint64) {
                         if (received > maxSize) {
                             reply->setProperty(kTooLarge, true);
                             reply->abort();
                         }
                     });
    return reply;
}

std::optional<QByteArray> readBody(QNetworkReply* reply, qint64 maxSize, QString* error) {
    const auto tooLarge = [&] {
        *error = QStringLiteral("larger than %1 bytes").arg(maxSize);
        return std::nullopt;
    };
    if (reply->property(kTooLarge).toBool()) {
        return tooLarge();
    }
    if (reply->error() != QNetworkReply::NoError) {
        *error = reply->errorString();
        return std::nullopt;
    }
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (status.isValid() && (status.toInt() < 200 || status.toInt() > 299)) {
        *error = QStringLiteral("HTTP %1").arg(status.toInt());
        return std::nullopt;
    }
    QByteArray body = reply->readAll();
    if (body.size() > maxSize) {
        return tooLarge();
    }
    return body;
}

void drop(QNetworkReply* reply, const QObject* receiver) {
    if (reply) {
        reply->disconnect(receiver);
        reply->abort();
        reply->deleteLater();
    }
}

}  // namespace shared::update_check
