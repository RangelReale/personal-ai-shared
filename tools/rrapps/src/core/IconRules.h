#pragma once

#include <QString>
#include <QStringList>

// Picks the file in a repository that is most likely an app's icon, from the paths of the
// repository's tree. The rules are written for how my repositories lay out icons, for example:
//
//   resources/favdir.ico                      a C++/Qt app: resources/<app>.ico
//   icon/pianomachine-256.png                 icon/<app>-<size>.png (beats pm-library-256.png)
//   icon/icon-256.png                         icon/icon-<size>.png
//   resources/app/icons/mirantepages-256.png  resources/app/icons/<app>-<size>.png
//   apps/qgpui/icons/qgpui-256.png            a folder named after the app
//   resources/app/app.ico                     app.ico
//   android/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png
//
// Only PNG and ICO count (Qt reads both without extra modules); tray, monochrome, foreground,
// background, badge, test and screenshot images never do.
namespace IconRules {

// The score of one path for an app named `appName` (also tried: `repo`); below 0: never.
int score(const QString &path, const QString &appName, const QString &repo);

// The best path, or empty when no path scores.
QString pick(const QStringList &paths, const QString &appName, const QString &repo);

} // namespace IconRules
