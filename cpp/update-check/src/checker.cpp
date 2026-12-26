#include "fetch.h"
#include "log.h"
#include "shared/update_check.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <utility>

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
    if (!m_options.changelogUrl.isEmpty()) {
        Changelog::Options changelog;
        changelog.appName = m_options.appName;
        changelog.currentVersion = m_options.currentVersion;
        changelog.url = m_options.changelogUrl;
        changelog.network = m_network;
        changelog.timeout = m_options.timeout;
        m_changelog = new Changelog(changelog, this);
        connect(m_changelog, &Changelog::finished, this, [this](const QList<Release>& releases) {
            Update& update = *m_found.update;
            update.releases = releasesSince(releases, m_options.currentVersion, update);
            finish(std::exchange(m_found, {}));
        });
    }
}

Checker::~Checker() {
    delete m_changelog;  // before the network that it uses
    drop(m_reply, this);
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

    QNetworkReply* reply =
        get(m_network, m_options.manifestUrl,
            QStringLiteral("%1/%2").arg(m_options.appName, m_options.currentVersion),
            m_options.timeout, m_options.maxSize);
    m_reply = reply;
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

    QString error;
    const auto body = readBody(reply, m_options.maxSize, &error);
    if (!body) {
        fail(error);
        return;
    }
    const auto manifest = parseManifest(*body, &error);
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
        if (m_changelog) {
            m_found = result;
            m_changelog->fetch();
            return;
        }
        result.update->releases = releasesSince({}, m_options.currentVersion, *result.update);
    }
    finish(result);
}

void Checker::finish(Result result) {
    m_running = false;
    emit finished(result);
}

}  // namespace shared::update_check
