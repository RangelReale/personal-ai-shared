#include "shared/update_check.h"

#include "log.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QSysInfo>

namespace shared::update_check {

Q_LOGGING_CATEGORY(lcUpdateCheck, "shared.update_check", QtInfoMsg)

namespace {

struct Version {
    QStringList core;        // three numbers, as digits (any length)
    QStringList prerelease;  // empty for a release
};

bool isDigits(QStringView s) {
    if (s.isEmpty()) {
        return false;
    }
    for (QChar c : s) {
        if (c < u'0' || c > u'9') {
            return false;
        }
    }
    return true;
}

bool isIdentifier(QStringView s) {
    if (s.isEmpty()) {
        return false;
    }
    for (QChar c : s) {
        const bool ok = (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'z') ||
                        (c >= u'A' && c <= u'Z') || c == u'-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool hasLeadingZero(QStringView digits) { return digits.size() > 1 && digits.front() == u'0'; }

std::optional<Version> parseVersion(QStringView s) {
    if (s.startsWith(u'v') || s.startsWith(u'V')) {
        s = s.mid(1);
    }
    // Build metadata: validated, then ignored.
    if (const qsizetype plus = s.indexOf(u'+'); plus >= 0) {
        for (QStringView id : s.mid(plus + 1).split(u'.')) {
            if (!isIdentifier(id)) {
                return std::nullopt;
            }
        }
        s = s.left(plus);
    }
    Version v;
    QStringView core = s;
    if (const qsizetype dash = s.indexOf(u'-'); dash >= 0) {
        core = s.left(dash);
        for (QStringView id : s.mid(dash + 1).split(u'.')) {
            if (!isIdentifier(id) || (isDigits(id) && hasLeadingZero(id))) {
                return std::nullopt;
            }
            v.prerelease.append(id.toString());
        }
    }
    const auto parts = core.split(u'.');
    if (parts.size() != 3) {
        return std::nullopt;
    }
    for (QStringView part : parts) {
        if (!isDigits(part) || hasLeadingZero(part)) {
            return std::nullopt;
        }
        v.core.append(part.toString());
    }
    return v;
}

// Numbers as digit strings without leading zeros: the longer is larger, else compare text.
int compareNumbers(const QString& a, const QString& b) {
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    const int c = a.compare(b);
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

int compareIdentifiers(const QString& a, const QString& b) {
    const bool an = isDigits(a);
    const bool bn = isDigits(b);
    if (an && bn) {
        return compareNumbers(a, b);
    }
    if (an != bn) {
        return an ? -1 : 1;  // a number is lower than text
    }
    const int c = a.compare(b);  // ASCII order (identifiers are ASCII)
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

int compare(const Version& a, const Version& b) {
    for (int i = 0; i < 3; ++i) {
        if (const int c = compareNumbers(a.core[i], b.core[i]); c != 0) {
            return c;
        }
    }
    if (a.prerelease.isEmpty() || b.prerelease.isEmpty()) {
        if (a.prerelease.isEmpty() && b.prerelease.isEmpty()) {
            return 0;
        }
        return a.prerelease.isEmpty() ? 1 : -1;  // a release is higher than its prerelease
    }
    const qsizetype n = std::min(a.prerelease.size(), b.prerelease.size());
    for (qsizetype i = 0; i < n; ++i) {
        if (const int c = compareIdentifiers(a.prerelease[i], b.prerelease[i]); c != 0) {
            return c;
        }
    }
    if (a.prerelease.size() == b.prerelease.size()) {
        return 0;
    }
    return a.prerelease.size() < b.prerelease.size() ? -1 : 1;
}

std::optional<QUrl> httpUrl(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    const QUrl url(value.toString(), QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || (scheme != u"https" && scheme != u"http") || url.host().isEmpty()) {
        return std::nullopt;
    }
    return url;
}

void setError(QString* error, const QString& message) {
    if (error) {
        *error = message;
    }
}

}  // namespace

std::optional<int> compareVersions(QStringView a, QStringView b) {
    const auto va = parseVersion(a);
    const auto vb = parseVersion(b);
    if (!va || !vb) {
        return std::nullopt;
    }
    return compare(*va, *vb);
}

bool isValidVersion(QStringView version) { return parseVersion(version).has_value(); }

std::optional<Manifest> parseManifest(const QByteArray& json, QString* error) {
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("not JSON: %1").arg(parseError.errorString()));
        return std::nullopt;
    }
    if (!doc.isObject()) {
        setError(error, QStringLiteral("not a JSON object"));
        return std::nullopt;
    }
    const QJsonObject root = doc.object();

    const QJsonValue schema = root.value(u"schema");
    if (!schema.isDouble() || schema.toDouble() != 1.0) {
        setError(error, QStringLiteral("unsupported schema"));
        return std::nullopt;
    }

    Manifest m;
    const QJsonValue version = root.value(u"version");
    if (!version.isString() || !isValidVersion(version.toString())) {
        setError(error, QStringLiteral("missing or invalid version"));
        return std::nullopt;
    }
    m.version = version.toString();

    const auto url = httpUrl(root.value(u"url"));
    if (!url) {
        setError(error, QStringLiteral("missing or invalid url"));
        return std::nullopt;
    }
    m.url = *url;

    m.tag = root.value(u"tag").toString();
    m.notes = root.value(u"notes").toString();
    if (const QJsonValue published = root.value(u"published"); published.isString()) {
        m.published = QDateTime::fromString(published.toString(), Qt::ISODate);
    }

    const QJsonObject assets = root.value(u"assets").toObject();
    for (auto it = assets.begin(); it != assets.end(); ++it) {
        if (!it.value().isObject()) {
            continue;
        }
        const QJsonObject a = it.value().toObject();
        const auto assetUrl = httpUrl(a.value(u"url"));
        if (!assetUrl) {
            continue;
        }
        Asset asset;
        asset.key = it.key();
        asset.name = a.value(u"name").toString();
        asset.url = *assetUrl;
        if (const QJsonValue size = a.value(u"size"); size.isDouble() && size.toDouble() >= 0) {
            asset.size = static_cast<qint64>(size.toDouble());
        }
        asset.sha256 = a.value(u"sha256").toString().toLower();
        m.assets.emplace(asset.key, asset);
    }
    return m;
}

Platform currentPlatform() {
    Platform p;
#if defined(Q_OS_WIN)
    p.os = QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    p.os = QStringLiteral("macos");
#elif defined(Q_OS_LINUX)
    p.os = QStringLiteral("linux");
#else
    p.os = QSysInfo::productType();
#endif
    // The machine's CPU, not the build's: an x86_64 build on an arm64 Mac or PC should offer
    // the native download.
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == u"x86_64") {
        p.arch = QStringLiteral("x86_64");
    } else if (cpu == u"arm64") {
        p.arch = QStringLiteral("aarch64");
    } else if (cpu == u"i386") {
        p.arch = QStringLiteral("x86");
    } else {
        p.arch = cpu;
    }
    return p;
}

std::optional<Asset> findAsset(const Manifest& manifest, const Platform& platform) {
    QStringList keys{platform.os + u'-' + platform.arch};
    if (platform.os == u"macos") {
        keys.append(QStringLiteral("macos-universal"));
    }
    keys.append(platform.os);
    for (const QString& key : keys) {
        if (const auto it = manifest.assets.find(key); it != manifest.assets.end()) {
            return it->second;
        }
    }
    return std::nullopt;
}

bool isDue(const State& state, const QDateTime& now, Trigger trigger) {
    if (trigger == Trigger::Manual) {
        return true;
    }
    if (!state.enabled) {
        return false;
    }
    if (!state.lastCheck.isValid() || state.lastCheck > now) {
        return true;  // never checked, or the clock moved back
    }
    return state.lastCheck.secsTo(now) >= 24 * 60 * 60;
}

std::optional<Update> evaluate(const Manifest& manifest, QStringView currentVersion,
                               const State& state, Trigger trigger, const Platform& platform) {
    const auto newer = compareVersions(manifest.version, currentVersion);
    if (!newer) {
        qCWarning(lcUpdateCheck) << "cannot compare versions" << manifest.version
                                 << currentVersion.toString();
        return std::nullopt;
    }
    if (*newer <= 0) {
        return std::nullopt;
    }
    if (trigger == Trigger::Automatic && !state.skippedVersion.isEmpty()) {
        const auto pastSkipped = compareVersions(manifest.version, state.skippedVersion);
        if (pastSkipped && *pastSkipped <= 0) {
            qCInfo(lcUpdateCheck) << "version" << manifest.version << "is skipped";
            return std::nullopt;
        }
    }
    Update u;
    u.version = manifest.version;
    u.notes = manifest.notes;
    u.published = manifest.published;
    u.url = manifest.url;
    u.asset = findAsset(manifest, platform);
    return u;
}

QUrl manifestUrl(QStringView owner, QStringView repo) {
    return QUrl(QStringLiteral("https://github.com/%1/%2/releases/latest/download/update.json")
                    .arg(owner, repo));
}

}  // namespace shared::update_check
