#pragma once

#include "AppEntry.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>

class GitHub;

// Each app's icon, found in its repository by IconRules and kept on disk. A repository's tree is
// read again only when the app's release tag changes, so a refresh costs nothing once every
// icon is known.
class IconCache : public QObject
{
    Q_OBJECT

public:
    // `folder`: where icons and index.json go; empty for the cache location.
    IconCache(GitHub *github, const QString &folder = {}, QObject *parent = nullptr);

    // The icon file of an app, or empty when none is known (yet).
    QString iconPath(const QString &id) const;

    // Looks for the icons of apps whose tag changed since their icon was looked for.
    void update(const AppList &apps, const std::function<QString(const QString &owner)> &tokenFor);

signals:
    void iconChanged(const QString &id);

private:
    struct Record {
        QString tag;
        QString source;  // the path in the repository; empty: nothing found
        QString file;    // the file name in m_folder
    };

    void lookUp(const AppEntry &app, const QString &token);
    void store(const QString &id, const Record &record);
    void loadIndex();
    void saveIndex() const;

    GitHub *m_github;
    QString m_folder;
    QHash<QString, Record> m_index;
    QSet<QString> m_running;
};
