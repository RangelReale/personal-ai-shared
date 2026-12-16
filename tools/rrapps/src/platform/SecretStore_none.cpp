#include "core/SecretStore.h"

#include <QCoreApplication>

namespace SecretStore {

QString storeName()
{
    return {};
}

QString read(const QString &)
{
    return {};
}

bool write(const QString &, const QString &, QString *error)
{
    *error = QCoreApplication::translate("SecretStore", "this platform has no secret store.");
    return false;
}

} // namespace SecretStore
