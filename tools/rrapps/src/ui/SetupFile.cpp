#include "SetupFile.h"

#include <QXmlStreamReader>

namespace SetupFile {

QString mountPointFromPlist(const QByteArray &plist)
{
    // <key>mount-point</key><string>/Volumes/App 1.2.0</string>, in one of system-entities.
    QXmlStreamReader xml(plist);
    bool next = false;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == QLatin1String("key")) {
            next = xml.readElementText() == QLatin1String("mount-point");
        } else if (next && xml.name() == QLatin1String("string")) {
            const QString point = xml.readElementText();
            if (!point.isEmpty())
                return point;
            next = false;
        } else {
            next = false;
        }
    }
    return {};
}

} // namespace SetupFile
