#include "Settings.h"

#include "SecretStore.h"

#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#include <optional>

std::unique_ptr<QSettings> Settings::open()
{
    const QString file = qEnvironmentVariable("RRAPPS_SETTINGS_FILE");
    if (!file.isEmpty())
        return std::make_unique<QSettings>(file, QSettings::IniFormat);
    return std::make_unique<QSettings>();
}

Settings Settings::load()
{
    const std::unique_ptr<QSettings> s = open();
    Settings out;
    if (s->contains(QStringLiteral("owners")))
        out.owners = s->value(QStringLiteral("owners")).toStringList();
    out.useGhCli = s->value(QStringLiteral("useGhCli"), out.useGhCli).toBool();
    out.includeArchived = s->value(QStringLiteral("includeArchived"), out.includeArchived).toBool();
    out.refreshMinutes = qBound(5, s->value(QStringLiteral("refreshMinutes"), out.refreshMinutes).toInt(),
                                24 * 60);
    out.notify = s->value(QStringLiteral("notify"), out.notify).toBool();
    out.notified = s->value(QStringLiteral("notified")).toStringList();
    s->beginGroup(QStringLiteral("installedNames"));
    for (const QString &key : s->childKeys())
        out.installedNames.insert(QString(key).replace(QLatin1Char('|'), QLatin1Char('/')),
                                  s->value(key).toString());
    s->endGroup();
    return out;
}

void Settings::save() const
{
    const std::unique_ptr<QSettings> s = open();
    s->setValue(QStringLiteral("owners"), owners);
    s->setValue(QStringLiteral("useGhCli"), useGhCli);
    s->setValue(QStringLiteral("includeArchived"), includeArchived);
    s->setValue(QStringLiteral("refreshMinutes"), refreshMinutes);
    s->setValue(QStringLiteral("notify"), notify);
    // Only the newest few hundred: enough to never notify twice about a version.
    s->setValue(QStringLiteral("notified"), notified.mid(qMax(0, notified.size() - 500)));
    s->remove(QStringLiteral("installedNames"));
    s->beginGroup(QStringLiteral("installedNames"));
    // QSettings reads a slash in a key as a group.
    for (auto it = installedNames.cbegin(); it != installedNames.cend(); ++it) {
        if (!it.value().isEmpty())
            s->setValue(QString(it.key()).replace(QLatin1Char('/'), QLatin1Char('|')), it.value());
    }
    s->endGroup();
}

namespace Tokens {

QString ownerKey(const QString &owner)
{
    return QStringLiteral("github-token:") + owner.toLower();
}

QString defaultKey()
{
    return QStringLiteral("github-token");
}

QString ghCliToken()
{
    // An app started from Finder or at sign-in does not get the shell's PATH.
    QString gh = QStandardPaths::findExecutable(QStringLiteral("gh"));
    if (gh.isEmpty()) {
        gh = QStandardPaths::findExecutable(
            QStringLiteral("gh"), {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin"),
                                   QStringLiteral("C:/Program Files/GitHub CLI")});
    }
    if (gh.isEmpty())
        return {};
    QProcess process;
    process.start(gh, {QStringLiteral("auth"), QStringLiteral("token"), QStringLiteral("--hostname"),
                       QStringLiteral("github.com")});
    if (!process.waitForFinished(10000)) {
        process.kill();
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {};
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

std::function<QString(const QString &)> resolver(const Settings &settings)
{
    struct Cache {
        QHash<QString, QString> owners;
        std::optional<QString> fallback;
    };
    auto cache = std::make_shared<Cache>();
    const bool useGh = settings.useGhCli;
    return [cache, useGh](const QString &owner) -> QString {
        auto it = cache->owners.constFind(owner);
        if (it == cache->owners.cend())
            it = cache->owners.insert(owner, SecretStore::read(ownerKey(owner)));
        if (!it->isEmpty())
            return *it;
        if (!cache->fallback) {
            QString token = SecretStore::read(defaultKey());
            if (token.isEmpty() && useGh)
                token = ghCliToken();
            cache->fallback = token;
        }
        return *cache->fallback;
    };
}

} // namespace Tokens
