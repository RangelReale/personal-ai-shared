#include "log.h"
#include "shared/update_check.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace shared::update_check {

Checker::Checker(Options options, QObject* parent)
    : QObject(parent), m_options(std::move(options)) {
    m_network = m_options.network ? m_options.network : new QNetworkAccessManager(this);
    if (!m_options.clock) {
        m_options.clock = [] { return QDateTime::currentDateTimeUtc(); };
    }
    if (!m_options.platform) {
        m_options.platform = currentPlatform();
    }
}

Checker::~Checker() {
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

bool Checker::isRunning() const { return m_running; }

void Checker::check(const State& state, Trigger trigger) {
    if (m_running) {
        qCInfo(lcUpdateCheck) << "a check is already running";
        return;
    }
    m_running = true;

    if (!isDue(state, m_options.clock(), trigger)) {
        Result result;
        result.outcome = Result::Outcome::NotDue;
        result.state = state;
        // finished() always comes from the event loop, never from inside check().
        QMetaObject::invokeMethod(
            this, [this, result] { finish(result); }, Qt::QueuedConnection);
        return;
    }

    QNetworkRequest request(m_options.manifestUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("%1/%2").arg(m_options.appName, m_options.currentVersion));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(m_options.timeout);

    QNetworkReply* reply = m_network->get(request);
    m_reply = reply;
    const qint64 maxSize = m_options.maxSize;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply, maxSize](qint64 received, qint64) {
        if (received > maxSize) {
            reply->setProperty("shared_update_check_too_large", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, state, trigger] { onReplyFinished(reply, state, trigger); });
}

void Checker::onReplyFinished(QNetworkReply* reply, const State& state, Trigger trigger) {
    reply->deleteLater();
    if (m_reply == reply) {
        m_reply = nullptr;
    }

    Result result;
    result.state = state;
    const auto fail = [&](const QString& error) {
        qCWarning(lcUpdateCheck).noquote()
            << "update check failed:" << m_options.manifestUrl.toDisplayString() << error;
        result.outcome = Result::Outcome::Failed;
        result.error = error;
        finish(result);
    };

    if (reply->property("shared_update_check_too_large").toBool()) {
        fail(QStringLiteral("manifest larger than %1 bytes").arg(m_options.maxSize));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        fail(reply->errorString());
        return;
    }
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (status.isValid() && (status.toInt() < 200 || status.toInt() > 299)) {
        fail(QStringLiteral("HTTP %1").arg(status.toInt()));
        return;
    }
    const QByteArray body = reply->readAll();
    if (body.size() > m_options.maxSize) {
        fail(QStringLiteral("manifest larger than %1 bytes").arg(m_options.maxSize));
        return;
    }

    QString error;
    const auto manifest = parseManifest(body, &error);
    if (!manifest) {
        fail(error);
        return;
    }

    result.state.lastCheck = m_options.clock().toUTC();
    result.update =
        evaluate(*manifest, m_options.currentVersion, state, trigger, *m_options.platform);
    result.outcome =
        result.update ? Result::Outcome::UpdateAvailable : Result::Outcome::UpToDate;
    if (result.update) {
        qCInfo(lcUpdateCheck) << "update available:" << result.update->version;
    }
    finish(result);
}

void Checker::finish(Result result) {
    m_running = false;
    emit finished(result);
}

}  // namespace shared::update_check
