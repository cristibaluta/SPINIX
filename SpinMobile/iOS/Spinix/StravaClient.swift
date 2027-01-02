//
//  StravaClient.swift
//  Spinix
//

import AuthenticationServices
import Foundation
import Observation
import Security
import SwiftUI  // WebAuthenticationSession

/// Strava login (OAuth) and activity upload over the REST API, with Apple frameworks only.
/// https://developers.strava.com/docs/authentication/
/// https://developers.strava.com/docs/uploads/
///
/// Needs StravaSecrets.plist in the app (ClientID, ClientSecret from
/// strava.com/settings/api, Authorization Callback Domain "localhost"). The file is
/// gitignored. The secret ships inside the app, so this suits personal use; a public
/// release should do the token calls on a server.
/// Tokens are kept in the Keychain.
@MainActor
@Observable
final class StravaClient {

    enum StravaError: LocalizedError {
        case notConfigured
        case notConnected
        case denied
        case missingWriteScope
        case revoked
        case http(Int, String)
        case processing(String)
        case stillProcessing

        var errorDescription: String? {
            switch self {
            case .notConfigured: "Add the Strava client ID and secret to StravaSecrets.plist."
            case .notConnected: "Not connected to Strava."
            case .denied: "Strava access was not granted."
            case .missingWriteScope: "Allow “Upload your activities to Strava” when connecting."
            case .revoked: "Strava access expired or was revoked. Connect again in Settings."
            case .http(let code, let message): "Strava error \(code): \(message)"
            case .processing(let message): message
            case .stillProcessing: "Strava is still processing the upload. Check strava.com in a minute."
            }
        }
    }

    private(set) var athleteName: String?
    var isConfigured: Bool { secrets != nil }
    var isConnected: Bool { tokens != nil }

    private struct Secrets: Decodable {
        let ClientID: String
        let ClientSecret: String
    }

    private struct Tokens: Codable {
        var accessToken: String
        var refreshToken: String
        var expiresAt: Int64
        var athleteName: String?
    }

    @ObservationIgnored private let secrets: Secrets?
    private var tokens: Tokens? {
        didSet {
            athleteName = tokens?.athleteName
            Self.saveToKeychain(tokens)
        }
    }
    @ObservationIgnored private var refreshing: Task<Tokens, Error>?

    private static let callbackScheme = "spinix"
    private static let redirectURI = "spinix://localhost"
    private static let api = URL(string: "https://www.strava.com/api/v3/")!

    init() {
        secrets = Bundle.main.url(forResource: "StravaSecrets", withExtension: "plist")
            .flatMap { try? Data(contentsOf: $0) }
            .flatMap { try? PropertyListDecoder().decode(Secrets.self, from: $0) }
            .flatMap { $0.ClientID.isEmpty || $0.ClientSecret.isEmpty ? nil : $0 }
        let stored = Self.loadFromKeychain()
        tokens = stored
        athleteName = stored?.athleteName
    }

    // MARK: Login

    /// Opens Strava's login page and stores the tokens. Throws
    /// `ASWebAuthenticationSessionError.canceledLogin` if the user closes it.
    func connect(using session: WebAuthenticationSession) async throws {
        guard let secrets else { throw StravaError.notConfigured }
        let state = UUID().uuidString
        var authorize = URLComponents(string: "https://www.strava.com/oauth/mobile/authorize")!
        authorize.queryItems = [
            URLQueryItem(name: "client_id", value: secrets.ClientID),
            URLQueryItem(name: "redirect_uri", value: Self.redirectURI),
            URLQueryItem(name: "response_type", value: "code"),
            URLQueryItem(name: "approval_prompt", value: "auto"),
            URLQueryItem(name: "scope", value: "activity:write"),
            URLQueryItem(name: "state", value: state),
        ]
        let callback = try await session.authenticate(using: authorize.url!, callbackURLScheme: Self.callbackScheme)

        let items = URLComponents(url: callback, resolvingAgainstBaseURL: false)?.queryItems ?? []
        func item(_ name: String) -> String? { items.first { $0.name == name }?.value }
        guard item("state") == state, item("error") == nil, let code = item("code") else {
            throw StravaError.denied
        }
        guard item("scope")?.split(separator: ",").contains("activity:write") == true else {
            throw StravaError.missingWriteScope
        }

        let data = try await post("https://www.strava.com/oauth/token", form: [
            ("client_id", secrets.ClientID),
            ("client_secret", secrets.ClientSecret),
            ("code", code),
            ("grant_type", "authorization_code"),
        ])
        let response = try Self.decoder.decode(TokenResponse.self, from: data)
        let name = [response.athlete?.firstname, response.athlete?.lastname]
            .compactMap { $0 }.joined(separator: " ")
        tokens = Tokens(accessToken: response.accessToken, refreshToken: response.refreshToken,
                        expiresAt: response.expiresAt, athleteName: name.isEmpty ? nil : name)
    }

    /// Revokes the app's access on Strava (best effort) and forgets the tokens.
    func disconnect() async {
        if let secrets, let tokens {
            var request = URLRequest(url: URL(string: "https://www.strava.com/oauth/revoke")!)
            request.httpMethod = "POST"
            let credentials = Data("\(secrets.ClientID):\(secrets.ClientSecret)".utf8).base64EncodedString()
            request.setValue("Basic \(credentials)", forHTTPHeaderField: "Authorization")
            request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            request.httpBody = Self.formBody([("token", tokens.refreshToken), ("token_type_hint", "refresh_token")])
            _ = try? await URLSession.shared.data(for: request)
        }
        tokens = nil
    }

    // MARK: Upload

    /// Uploads a FIT ride and waits until Strava has processed it. Returns the activity ID.
    /// `externalID` should be unique per ride; Strava rejects duplicates.
    func uploadRide(fit: Data, externalID: String) async throws -> Int64 {
        let boundary = "spinix-\(UUID().uuidString)"
        var body = Data()
        func field(_ name: String, _ value: Data, filename: String? = nil) {
            var header = "--\(boundary)\r\nContent-Disposition: form-data; name=\"\(name)\""
            if let filename {
                header += "; filename=\"\(filename)\"\r\nContent-Type: application/octet-stream"
            }
            body.append(Data((header + "\r\n\r\n").utf8))
            body.append(value)
            body.append(Data("\r\n".utf8))
        }
        field("data_type", Data("fit".utf8))
        field("sport_type", Data("Ride".utf8))
        field("external_id", Data(externalID.utf8))
        field("file", fit, filename: "\(externalID).fit")
        body.append(Data("--\(boundary)--\r\n".utf8))

        var request = URLRequest(url: Self.api.appending(path: "uploads"))
        request.httpMethod = "POST"
        request.setValue("multipart/form-data; boundary=\(boundary)", forHTTPHeaderField: "Content-Type")
        request.httpBody = body
        var status = try Self.decoder.decode(UploadStatus.self, from: try await authorized(request))

        // Processing usually takes under 2 s; Strava asks to poll at most once a second.
        for _ in 0..<30 {
            if let error = status.error { throw StravaError.processing(error) }
            if let activityID = status.activityId { return activityID }
            try await Task.sleep(for: .seconds(2))
            let poll = URLRequest(url: Self.api.appending(path: "uploads/\(status.id)"))
            status = try Self.decoder.decode(UploadStatus.self, from: try await authorized(poll))
        }
        throw StravaError.stillProcessing
    }

    // MARK: HTTP

    private struct TokenResponse: Decodable {
        struct Athlete: Decodable {
            let firstname: String?
            let lastname: String?
        }
        let accessToken: String
        let refreshToken: String
        let expiresAt: Int64
        let athlete: Athlete?
    }

    private struct UploadStatus: Decodable {
        let id: Int64
        let error: String?
        let activityId: Int64?
    }

    private struct ErrorResponse: Decodable {
        let message: String?
        let error: String?
    }

    private static let decoder: JSONDecoder = {
        let decoder = JSONDecoder()
        decoder.keyDecodingStrategy = .convertFromSnakeCase
        return decoder
    }()

    private func authorized(_ request: URLRequest) async throws -> Data {
        var request = request
        request.setValue("Bearer \(try await accessToken())", forHTTPHeaderField: "Authorization")
        return try await send(request)
    }

    /// A valid access token, refreshed when it expires within 5 minutes. Concurrent
    /// callers share one refresh: each refresh invalidates the previous refresh token.
    private func accessToken() async throws -> String {
        guard let tokens else { throw StravaError.notConnected }
        if tokens.expiresAt > Int64(Date().timeIntervalSince1970) + 300 {
            return tokens.accessToken
        }
        if let refreshing {
            return try await refreshing.value.accessToken
        }
        let task = Task { try await refresh(tokens) }
        refreshing = task
        defer { refreshing = nil }
        return try await task.value.accessToken
    }

    private func refresh(_ old: Tokens) async throws -> Tokens {
        guard let secrets else { throw StravaError.notConfigured }
        let data: Data
        do {
            data = try await post("https://www.strava.com/oauth/token", form: [
                ("client_id", secrets.ClientID),
                ("client_secret", secrets.ClientSecret),
                ("grant_type", "refresh_token"),
                ("refresh_token", old.refreshToken),
            ])
        } catch StravaError.http(400, _) {
            tokens = nil  // refresh token no longer valid
            throw StravaError.revoked
        }
        let response = try Self.decoder.decode(TokenResponse.self, from: data)
        let new = Tokens(accessToken: response.accessToken, refreshToken: response.refreshToken,
                         expiresAt: response.expiresAt, athleteName: old.athleteName)
        tokens = new
        return new
    }

    private func post(_ url: String, form: [(String, String)]) async throws -> Data {
        var request = URLRequest(url: URL(string: url)!)
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.httpBody = Self.formBody(form)
        return try await send(request)
    }

    private func send(_ request: URLRequest) async throws -> Data {
        let (data, response) = try await URLSession.shared.data(for: request)
        let code = (response as? HTTPURLResponse)?.statusCode ?? 0
        if (200..<300).contains(code) { return data }
        if code == 401 {
            tokens = nil
            throw StravaError.revoked
        }
        let parsed = try? Self.decoder.decode(ErrorResponse.self, from: data)
        let message = parsed?.error ?? parsed?.message ?? String(decoding: data.prefix(200), as: UTF8.self)
        throw StravaError.http(code, message)
    }

    private static func formBody(_ fields: [(String, String)]) -> Data {
        var allowed = CharacterSet.alphanumerics
        allowed.insert(charactersIn: "-._~")
        let text = fields.map { name, value in
            "\(name)=\(value.addingPercentEncoding(withAllowedCharacters: allowed) ?? "")"
        }.joined(separator: "&")
        return Data(text.utf8)
    }

    // MARK: Keychain

    private static let keychainItem: [String: Any] = [
        kSecClass as String: kSecClassGenericPassword,
        kSecAttrService as String: "ro.imagin.spinix.strava",
        kSecAttrAccount as String: "tokens",
    ]

    private static func loadFromKeychain() -> Tokens? {
        var query = keychainItem
        query[kSecReturnData as String] = true
        query[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: CFTypeRef?
        guard SecItemCopyMatching(query as CFDictionary, &result) == errSecSuccess,
              let data = result as? Data else { return nil }
        return try? JSONDecoder().decode(Tokens.self, from: data)
    }

    private static func saveToKeychain(_ tokens: Tokens?) {
        SecItemDelete(keychainItem as CFDictionary)
        guard let tokens, let data = try? JSONEncoder().encode(tokens) else { return }
        var item = keychainItem
        item[kSecValueData as String] = data
        item[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
        SecItemAdd(item as CFDictionary, nil)
    }
}
