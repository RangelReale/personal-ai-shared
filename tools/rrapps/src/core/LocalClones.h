#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>

class QThread;

// Git clones of the listed repositories on this computer, found by walking folders the user
// picks. A clone is a folder with a `.git` folder whose `origin` remote points at
// github.com/<owner>/<repo>. Nothing runs git: the config file is read as text.
namespace LocalClones {

// Repository key -> the folders it is cloned in. The key is "owner/repo" in lower case, as
// GitHub names ignore case.
using Map = QMap<QString, QStringList>;

QString key(const QString &owner, const QString &repo);

// "owner/repo" (lower case) of a github.com remote URL: https, ssh:// or scp-like
// (git@github.com:owner/repo.git), with an ssh host alias such as github.com-work too. Empty
// for any other host or form.
QString githubRepo(const QString &remoteUrl);

// The URL of the `origin` remote in the text of a git config file; empty when there is none.
QString originUrl(const QString &configText);

// Folders the walk never enters: dependencies and build output (node_modules, build, target...)
// and system folders. Hidden folders (a leading dot) are skipped as well.
bool isSkippedFolder(const QString &name);

struct Result {
    Map clones;
    QStringList errors;  // roots that could not be read
};

// Walks each root (at most `maxDepth` folders down) and returns the clones whose owner is in
// `owners` (case ignored). Does not enter a clone, a symbolic link or a junction. Stops early,
// returning what it found, once `cancel` is set.
Result scan(const QStringList &roots, const QStringList &owners, int maxDepth = 6,
            const std::atomic_bool *cancel = nullptr);

// Runs scan() on a thread of its own and reports back on the thread it was started from.
class Scanner : public QObject
{
    Q_OBJECT

public:
    explicit Scanner(QObject *parent = nullptr);
    ~Scanner() override;

    bool isRunning() const { return m_thread != nullptr; }
    // Ignored while a scan runs.
    void start(const QStringList &roots, const QStringList &owners);

signals:
    void finished(const LocalClones::Map &clones, const QStringList &errors);

private:
    QThread *m_thread = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancel;
};

} // namespace LocalClones
