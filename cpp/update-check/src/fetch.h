// GET with the limits that every fetch of this module has.
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <chrono>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

namespace shared::update_check {

QNetworkReply* get(QNetworkAccessManager* network, const QUrl& url, const QString& userAgent,
                   std::chrono::milliseconds timeout, qint64 maxSize);

// The body of a finished reply; nullopt, with *error set, unless it was read whole.
std::optional<QByteArray> readBody(QNetworkReply* reply, qint64 maxSize, QString* error);

// Before its receiver goes: stops it, and it tells nobody.
void drop(QNetworkReply* reply, const QObject* receiver);

}  // namespace shared::update_check
