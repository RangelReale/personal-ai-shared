#pragma once

#include <QString>

// The GitHub tokens, kept by the OS: Windows Credential Manager (generic credentials named
// rrapps:<key>) or the macOS login keychain (service rrapps, account <key>). Never in settings.
// Platform code: src/platform/SecretStore_<platform>.cpp.
namespace SecretStore {

// Where secrets go, for the settings dialog; empty when this platform has no store.
QString storeName();

// Empty when there is none.
QString read(const QString &key);
// An empty secret removes it. On failure returns false and describes it in `error`.
bool write(const QString &key, const QString &secret, QString *error);

} // namespace SecretStore
