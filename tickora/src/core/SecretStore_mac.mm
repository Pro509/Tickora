// Tickora — AGPL-3.0. macOS Keychain backend for SecretStore.
#include <QString>

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace tickora {

static NSString* const kService = @"org.tickora.app";

static NSMutableDictionary* baseQuery(const QString& key) {
    NSMutableDictionary* q = [NSMutableDictionary dictionary];
    q[(__bridge id)kSecClass] = (__bridge id)kSecClassGenericPassword;
    q[(__bridge id)kSecAttrService] = kService;
    q[(__bridge id)kSecAttrAccount] = key.toNSString();
    return q;
}

bool keychain_remove(const QString& key) {
    OSStatus st = SecItemDelete((__bridge CFDictionaryRef)baseQuery(key));
    return st == errSecSuccess || st == errSecItemNotFound;
}

bool keychain_set(const QString& key, const QString& value) {
    keychain_remove(key);
    NSMutableDictionary* q = baseQuery(key);
    NSData* data = [value.toNSString() dataUsingEncoding:NSUTF8StringEncoding];
    q[(__bridge id)kSecValueData] = data;
    q[(__bridge id)kSecAttrAccessible] = (__bridge id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly;
    q[(__bridge id)kSecAttrLabel] = [NSString stringWithFormat:@"Tickora: %@", key.toNSString()];
    return SecItemAdd((__bridge CFDictionaryRef)q, nullptr) == errSecSuccess;
}

QString keychain_get(const QString& key) {
    NSMutableDictionary* q = baseQuery(key);
    q[(__bridge id)kSecReturnData] = @YES;
    q[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;
    CFTypeRef result = nullptr;
    if (SecItemCopyMatching((__bridge CFDictionaryRef)q, &result) != errSecSuccess || !result)
        return {};
    NSData* data = (__bridge_transfer NSData*)result;
    NSString* s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    return QString::fromNSString(s);
}

} // namespace tickora
