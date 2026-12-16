#include "core/SecretStore.h"

#include <QCoreApplication>

#include <windows.h>
#include <wincred.h>

namespace {

std::wstring target(const QString &key)
{
    return (QStringLiteral("rrapps:") + key).toStdWString();
}

QString lastError()
{
    return QCoreApplication::translate("SecretStore", "Credential Manager error %1")
        .arg(GetLastError());
}

} // namespace

namespace SecretStore {

QString storeName()
{
    return QCoreApplication::translate("SecretStore", "Windows Credential Manager");
}

QString read(const QString &key)
{
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target(key).c_str(), CRED_TYPE_GENERIC, 0, &cred))
        return {};
    const QString secret = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob),
                                             qsizetype(cred->CredentialBlobSize));
    CredFree(cred);
    return secret;
}

bool write(const QString &key, const QString &secret, QString *error)
{
    const std::wstring name = target(key);
    if (secret.isEmpty()) {
        if (CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND)
            return true;
        *error = lastError();
        return false;
    }
    QByteArray blob = secret.toUtf8();
    std::wstring user = L"rrapps";
    CREDENTIALW cred = {};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<wchar_t *>(name.c_str());
    cred.CredentialBlobSize = DWORD(blob.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(blob.data());
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = user.data();
    if (CredWriteW(&cred, 0))
        return true;
    *error = lastError();
    return false;
}

} // namespace SecretStore
