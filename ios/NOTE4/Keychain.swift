import Foundation
import Security

enum Credentials {
    private static func query(_ device: String) -> [String: Any] {
        [kSecClass as String: kSecClassGenericPassword,
         kSecAttrService as String: "com.lemoncandy.note4manager",
         kSecAttrAccount as String: device]
    }
    static func read(device: String) throws -> String {
        var q = query(device)
        q[kSecReturnData as String] = true
        q[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: CFTypeRef?
        let status = SecItemCopyMatching(q as CFDictionary, &result)
        if status == errSecItemNotFound { return "" }
        guard status == errSecSuccess, let data = result as? Data,
              let text = String(data: data, encoding: .utf8) else { throw TransportError.message("无法读取设备凭据") }
        return text
    }
    static func save(_ token: String, device: String) throws {
        let q = query(device)
        let data = Data(token.utf8)
        let updated = SecItemUpdate(q as CFDictionary, [kSecValueData as String: data] as CFDictionary)
        if updated == errSecSuccess { return }
        guard updated == errSecItemNotFound else { throw TransportError.message("无法更新设备凭据") }
        var entry = q
        entry[kSecValueData as String] = data
        entry[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
        guard SecItemAdd(entry as CFDictionary, nil) == errSecSuccess else { throw TransportError.message("无法保存设备凭据") }
    }
}
