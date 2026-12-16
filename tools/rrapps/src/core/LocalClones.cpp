#include "LocalClones.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <QUrl>

#include <algorithm>

namespace LocalClones {

namespace {

// A config value without its quotes and trailing comment.
QString configValue(QString value)
{
    value = value.trimmed();
    if (value.startsWith(QLatin1Char('"'))) {
        const qsizetype end = value.indexOf(QLatin1Char('"'), 1);
        return end < 0 ? value.mid(1) : value.mid(1, end - 1);
    }
    static const QRegularExpression comment(QStringLiteral("\\s+[#;].*$"));
    return value.remove(comment).trimmed();
}

bool isGitHubHost(const QString &host)
{
    // github.com-<name> is the usual ssh host alias for a second account.
    return host == QLatin1String("github.com") || host == QLatin1String("www.github.com")
           || host == QLatin1String("ssh.github.com") || host.startsWith(QLatin1String("github.com-"));
}

// The origin's owner/repo of the clone whose git folder is `gitDir`, or empty.
QString cloneRepo(const QString &gitDir)
{
    QFile config(gitDir + QStringLiteral("/config"));
    if (!config.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    // Config files are small; the cap keeps a stray huge file from stalling the scan.
    return githubRepo(originUrl(QString::fromUtf8(config.read(1024 * 1024))));
}

} // namespace

QString key(const QString &owner, const QString &repo)
{
    return (owner + QLatin1Char('/') + repo).toLower();
}

QString githubRepo(const QString &remoteUrl)
{
    const QString text = remoteUrl.trimmed();
    QString host;
    QString path;
    if (text.contains(QLatin1String("://"))) {
        const QUrl url(text);
        static const QStringList schemes{QStringLiteral("https"), QStringLiteral("http"),
                                         QStringLiteral("ssh"), QStringLiteral("git"),
                                         QStringLiteral("git+ssh"), QStringLiteral("ssh+git")};
        if (!url.isValid() || !schemes.contains(url.scheme().toLower()))
            return {};
        host = url.host();
        path = url.path();
    } else {
        // scp-like: [user@]host:path. A one-letter host is a Windows drive.
        static const QRegularExpression scp(
            QStringLiteral("^(?:[^@/\\\\]+@)?([^:/\\\\]{2,}):(.+)$"));
        const QRegularExpressionMatch m = scp.match(text);
        if (!m.hasMatch())
            return {};
        host = m.captured(1);
        path = m.captured(2);
    }
    if (!isGitHubHost(host.toLower()))
        return {};
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);
    while (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path.endsWith(QLatin1String(".git"), Qt::CaseInsensitive))
        path.chop(4);
    const QStringList parts = path.split(QLatin1Char('/'));
    if (parts.size() != 2 || parts[0].isEmpty() || parts[1].isEmpty()
        || parts[0] == QLatin1String("..") || parts[1] == QLatin1String(".."))
        return {};
    return key(parts[0], parts[1]);
}

QString originUrl(const QString &configText)
{
    static const QRegularExpression section(
        QStringLiteral("^\\[\\s*([A-Za-z0-9.-]+)(?:\\s+\"((?:[^\"\\\\]|\\\\.)*)\")?\\s*\\]"));
    static const QRegularExpression urlKey(QStringLiteral("^url\\s*=(.*)$"),
                                           QRegularExpression::CaseInsensitiveOption);
    bool inOrigin = false;
    const QStringList lines = configText.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            const QRegularExpressionMatch m = section.match(line);
            inOrigin = m.hasMatch()
                       && m.captured(1).compare(QLatin1String("remote"), Qt::CaseInsensitive) == 0
                       && m.captured(2) == QLatin1String("origin");
            continue;
        }
        if (!inOrigin)
            continue;
        // A remote may list several URLs; the first is the one git fetches from.
        const QRegularExpressionMatch m = urlKey.match(line);
        if (m.hasMatch())
            return configValue(m.captured(1));
    }
    return {};
}

bool isSkippedFolder(const QString &name)
{
    if (name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('$')))
        return true;
    static const QSet<QString> skipped{
        // Dependencies and build output.
        QStringLiteral("node_modules"), QStringLiteral("bower_components"),
        QStringLiteral("vendor"), QStringLiteral("build"), QStringLiteral("builds"),
        QStringLiteral("out"), QStringLiteral("dist"), QStringLiteral("target"),
        QStringLiteral("bin"), QStringLiteral("obj"), QStringLiteral("venv"),
        QStringLiteral("__pycache__"), QStringLiteral("pods"), QStringLiteral("deriveddata"),
        // System and app data, for a root as wide as the home folder or a drive.
        QStringLiteral("appdata"), QStringLiteral("library"), QStringLiteral("applications"),
        QStringLiteral("windows"), QStringLiteral("program files"),
        QStringLiteral("program files (x86)"), QStringLiteral("programdata"),
        QStringLiteral("system volume information")};
    const QString lower = name.toLower();
    return skipped.contains(lower) || lower.startsWith(QLatin1String("cmake-build-"));
}

Result scan(const QStringList &roots, const QStringList &owners, int maxDepth,
            const std::atomic_bool *cancel)
{
    QSet<QString> wanted;
    for (const QString &owner : owners)
        wanted.insert(owner.toLower());
    const auto cancelled = [cancel] { return cancel && cancel->load(); };

    Result result;
    const auto consider = [&](const QFileInfo &folder) -> bool {
        const QFileInfo dotGit(folder.absoluteFilePath() + QStringLiteral("/.git"));
        if (!dotGit.isDir())
            return false;
        const QString repo = cloneRepo(dotGit.absoluteFilePath());
        if (!repo.isEmpty() && wanted.contains(repo.section(QLatin1Char('/'), 0, 0))) {
            QStringList &paths = result.clones[repo];
            const QString path = QDir::cleanPath(folder.absoluteFilePath());
            if (!paths.contains(path))
                paths.append(path);
        }
        return true;
    };

    for (const QString &root : roots) {
        const QFileInfo rootInfo(root);
        if (!rootInfo.isDir() || !QDir(root).isReadable()) {
            result.errors << QDir::toNativeSeparators(root);
            continue;
        }
        if (consider(rootInfo))
            continue;
        QList<std::pair<QString, int>> pending{{rootInfo.absoluteFilePath(), 0}};
        while (!pending.isEmpty() && !cancelled()) {
            const auto [path, depth] = pending.takeLast();
            const QFileInfoList children = QDir(path).entryInfoList(
                QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
            for (const QFileInfo &child : children) {
                if (cancelled())
                    break;
                if (child.isSymLink() || child.isJunction() || child.fileName().startsWith(QLatin1Char('.')))
                    continue;
                // A clone is checked even under a skipped name: a repository may be called dist.
                if (consider(child) || isSkippedFolder(child.fileName()))
                    continue;
                if (depth + 1 < maxDepth)
                    pending.append({child.absoluteFilePath(), depth + 1});
            }
        }
    }
    for (QStringList &paths : result.clones)
        paths.sort(Qt::CaseInsensitive);
    return result;
}

Scanner::Scanner(QObject *parent)
    : QObject(parent)
{
}

Scanner::~Scanner()
{
    if (!m_thread)
        return;
    m_cancel->store(true);
    m_thread->wait();
    delete m_thread;
}

void Scanner::start(const QStringList &roots, const QStringList &owners)
{
    if (m_thread)
        return;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    auto result = std::make_shared<Result>();
    auto cancel = m_cancel;
    m_thread = QThread::create([roots, owners, result, cancel] {
        *result = scan(roots, owners, 6, cancel.get());
    });
    connect(m_thread, &QThread::finished, this, [this, result] {
        m_thread->deleteLater();
        m_thread = nullptr;
        emit finished(result->clones, result->errors);
    });
    m_thread->start(QThread::LowPriority);
}

} // namespace LocalClones
