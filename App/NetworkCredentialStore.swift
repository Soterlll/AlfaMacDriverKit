import Foundation
import Security

enum NetworkCredentialStoreError: Error, Equatable {
  case invalidCredential
  case unexpectedStatus(OSStatus)
}

struct NetworkCredentialStore {
  private static let service =
    "com.MohallabKanan.AlfaMacDriver.WPA2Personal"

  func save(_ credential: Data, networkIdentifier: String) throws {
    guard (8...63).contains(credential.count),
      !networkIdentifier.isEmpty
    else {
      throw NetworkCredentialStoreError.invalidCredential
    }

    let query = baseQuery(networkIdentifier: networkIdentifier)
    let attributes = [kSecValueData as String: credential]
    let updateStatus = SecItemUpdate(
      query as CFDictionary,
      attributes as CFDictionary
    )
    if updateStatus == errSecItemNotFound {
      var insertion = query
      insertion[kSecValueData as String] = credential
      insertion[kSecAttrAccessible as String] =
        kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
      let insertionStatus = SecItemAdd(insertion as CFDictionary, nil)
      guard insertionStatus == errSecSuccess else {
        throw NetworkCredentialStoreError.unexpectedStatus(insertionStatus)
      }
    } else if updateStatus != errSecSuccess {
      throw NetworkCredentialStoreError.unexpectedStatus(updateStatus)
    }
  }

  func load(networkIdentifier: String) throws -> Data? {
    guard !networkIdentifier.isEmpty else {
      throw NetworkCredentialStoreError.invalidCredential
    }
    var query = baseQuery(networkIdentifier: networkIdentifier)
    query[kSecReturnData as String] = true
    query[kSecMatchLimit as String] = kSecMatchLimitOne
    var result: CFTypeRef?
    let status = SecItemCopyMatching(query as CFDictionary, &result)
    if status == errSecItemNotFound {
      return nil
    }
    guard status == errSecSuccess, let credential = result as? Data else {
      throw NetworkCredentialStoreError.unexpectedStatus(status)
    }
    return credential
  }

  func delete(networkIdentifier: String) throws {
    guard !networkIdentifier.isEmpty else {
      throw NetworkCredentialStoreError.invalidCredential
    }
    let status = SecItemDelete(
      baseQuery(networkIdentifier: networkIdentifier) as CFDictionary
    )
    guard status == errSecSuccess || status == errSecItemNotFound else {
      throw NetworkCredentialStoreError.unexpectedStatus(status)
    }
  }

  private func baseQuery(networkIdentifier: String) -> [String: Any] {
    [
      kSecClass as String: kSecClassGenericPassword,
      kSecAttrService as String: Self.service,
      kSecAttrAccount as String: networkIdentifier,
    ]
  }
}
