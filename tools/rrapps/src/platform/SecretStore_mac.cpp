#include "core/SecretStore.h"

#include <QCoreApplication>

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

namespace {

const CFStringRef Service = CFSTR("rrapps");

// A query for the generic password of `key`; the caller releases it.
CFMutableDictionaryRef makeQuery(const QString &key)
{
    CFMutableDictionaryRef query = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, Service);
    CFStringRef account = key.toCFString();
    CFDictionarySetValue(query, kSecAttrAccount, account);
    CFRelease(account);
    return query;
}

QString describe(OSStatus status)
{
    QString text;
    if (CFStringRef message = SecCopyErrorMessageString(status, nullptr)) {
        text = QString::fromCFString(message);
        CFRelease(message);
    }
    return QCoreApplication::translate("SecretStore", "Keychain error %1 %2").arg(status).arg(text);
}

} // namespace

namespace SecretStore {

QString storeName()
{
    return QCoreApplication::translate("SecretStore", "the macOS keychain");
}

QString read(const QString &key)
{
    CFMutableDictionaryRef query = makeQuery(key);
    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus status = SecItemCopyMatching(query, &result);
    CFRelease(query);
    if (status != errSecSuccess || !result)
        return {};
    const auto data = static_cast<CFDataRef>(result);
    const QString secret = QString::fromUtf8(reinterpret_cast<const char *>(CFDataGetBytePtr(data)),
                                             qsizetype(CFDataGetLength(data)));
    CFRelease(result);
    return secret;
}

bool write(const QString &key, const QString &secret, QString *error)
{
    CFMutableDictionaryRef query = makeQuery(key);
    OSStatus status = SecItemDelete(query);
    if (status != errSecSuccess && status != errSecItemNotFound) {
        CFRelease(query);
        *error = describe(status);
        return false;
    }
    if (secret.isEmpty()) {
        CFRelease(query);
        return true;
    }
    const QByteArray bytes = secret.toUtf8();
    CFDataRef data = CFDataCreate(kCFAllocatorDefault,
                                  reinterpret_cast<const UInt8 *>(bytes.constData()), bytes.size());
    CFDictionarySetValue(query, kSecValueData, data);
    CFRelease(data);
    status = SecItemAdd(query, nullptr);
    CFRelease(query);
    if (status == errSecSuccess)
        return true;
    *error = describe(status);
    return false;
}

} // namespace SecretStore
