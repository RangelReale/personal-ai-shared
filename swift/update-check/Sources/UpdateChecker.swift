import Foundation

/// What the app keeps between its starts.
public struct UpdateCheckState: Codable, Equatable, Sendable {
    /// Automatic checks. A manual check ignores this.
    public var isEnabled = true
    /// When a manifest was last read.
    public var lastCheck: Date?
    /// The version that the user doesn't want.
    public var skippedVersion: String?

    public init(isEnabled: Bool = true, lastCheck: Date? = nil, skippedVersion: String? = nil) {
        self.isEnabled = isEnabled
        self.lastCheck = lastCheck
        self.skippedVersion = skippedVersion
    }

    private enum CodingKeys: String, CodingKey {
        case isEnabled = "enabled"
        case lastCheck = "last_check"
        case skippedVersion = "skipped_version"
    }

    public init(from decoder: any Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        isEnabled = (try? values.decode(Bool.self, forKey: .isEnabled)) ?? true
        lastCheck = try? values.decode(Date.self, forKey: .lastCheck)
        skippedVersion = try? values.decode(String.self, forKey: .skippedVersion)
    }

    /// Whether a check may run now. An automatic one may once in 24 hours.
    public func isDue(_ trigger: UpdateTrigger, at now: Date) -> Bool {
        if trigger == .manual { return true }
        guard isEnabled else { return false }
        guard let lastCheck else { return true }
        // A last check in the future means that the clock was set back.
        return lastCheck > now || now.timeIntervalSince(lastCheck) >= 24 * 60 * 60
    }
}

public enum UpdateTrigger: String, Sendable {
    case automatic = "auto"
    /// The user asked.
    case manual
}

/// A newer version that the user should hear about.
public struct Update: Equatable, Sendable {
    public let version: String
    /// Markdown. Can be empty.
    public let notes: String
    /// The page of the release.
    public let url: URL
    /// The download for this system, when the release has one.
    public let asset: UpdateManifest.Asset?

    /// The download for this system, or else the page of the release.
    public var downloadURL: URL { asset?.url ?? url }

    /// Nil when the manifest has nothing to tell: it isn't newer, or the user skipped its version.
    public init?(
        _ manifest: UpdateManifest, currentVersion: String, state: UpdateCheckState, trigger: UpdateTrigger,
        platform: UpdatePlatform = .current
    ) {
        guard manifest.isNewer(than: currentVersion) == true else { return nil }
        if trigger == .automatic, let skipped = state.skippedVersion, manifest.isNewer(than: skipped) == false {
            return nil
        }
        version = manifest.version
        notes = manifest.notes
        url = manifest.url
        asset = manifest.asset(for: platform)
    }
}

/// Reads the `update.json` of the latest release, and says whether it is newer than the running app.
/// It never downloads or installs a version, and it shows and stores nothing.
///
/// This is the contract of `spec/update-check`.
public struct UpdateChecker: Sendable {
    /// For the log. It holds no text from macOS or from the server.
    public enum Problem: Error, Equatable, Sendable {
        /// Offline, or no complete answer in time.
        case noAnswer
        case status(Int)
        case tooLarge
        case noManifest
    }

    public enum Outcome: Equatable, Sendable {
        case notDue
        case upToDate
        case available(Update)
        case failed(Problem)
    }

    public struct Result: Equatable, Sendable {
        public let outcome: Outcome
        /// The state to keep.
        public let state: UpdateCheckState
        /// The manifest that was read, to show its version again after a new start.
        public let manifest: String?

        public init(outcome: Outcome, state: UpdateCheckState, manifest: String? = nil) {
            self.outcome = outcome
            self.state = state
            self.manifest = manifest
        }
    }

    private let appName: String
    private let currentVersion: String
    private let manifest: URL
    private let platform: UpdatePlatform
    private let timeout: TimeInterval
    private let largest: Int

    /// The address of the manifest of a repository's latest release on GitHub, which is never a prerelease.
    public static func manifestURL(owner: String, repo: String) -> URL? {
        URL(string: "https://github.com/\(owner)/\(repo)/releases/latest/download/update.json")
    }

    /// The server learns the name and the version of the app.
    public init(
        appName: String, currentVersion: String, manifest: URL, platform: UpdatePlatform = .current,
        timeout: TimeInterval = 15, largest: Int = 1024 * 1024
    ) {
        self.appName = appName
        self.currentVersion = currentVersion
        self.manifest = manifest
        self.platform = platform
        self.timeout = timeout
        self.largest = largest
    }

    public func check(_ state: UpdateCheckState, _ trigger: UpdateTrigger, now: Date = .now) async -> Result {
        guard state.isDue(trigger, at: now) else { return Result(outcome: .notDue, state: state) }
        let text: String
        do {
            text = try await fetch()
        } catch {
            return Result(outcome: .failed(error), state: state)
        }
        guard let read = UpdateManifest(text) else { return Result(outcome: .failed(.noManifest), state: state) }
        var next = state
        next.lastCheck = now
        let update = Update(read, currentVersion: currentVersion, state: state, trigger: trigger, platform: platform)
        return Result(outcome: update.map(Outcome.available) ?? .upToDate, state: next, manifest: text)
    }

    private func fetch() async throws(Problem) -> String {
        // It keeps no cookie and no copy.
        let configuration = URLSessionConfiguration.ephemeral
        configuration.httpShouldSetCookies = false
        configuration.urlCache = nil
        // For the whole answer, with its redirects.
        configuration.timeoutIntervalForResource = timeout
        let session = URLSession(configuration: configuration)
        defer { session.invalidateAndCancel() }
        var request = URLRequest(url: manifest, timeoutInterval: timeout)
        request.setValue("\(appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        // macOS would send the languages of the user.
        request.setValue("en", forHTTPHeaderField: "Accept-Language")
        do {
            let (bytes, response) = try await session.bytes(
                for: request, delegate: StaysSecure(isSecure: manifest.scheme == "https"))
            if let status = (response as? HTTPURLResponse)?.statusCode, !(200...299).contains(status) {
                throw Problem.status(status)
            }
            guard response.expectedContentLength <= largest else { throw Problem.tooLarge }
            var body: [UInt8] = []
            // Counted as it comes, because the length that the server said can be wrong or missing.
            for try await byte in bytes {
                guard body.count < largest else { throw Problem.tooLarge }
                body.append(byte)
            }
            return String(decoding: body, as: UTF8.self)
        } catch {
            throw error as? Problem ?? .noAnswer
        }
    }
}

/// Follows no redirect from a secure address to one without encryption.
private final class StaysSecure: NSObject, URLSessionTaskDelegate, Sendable {
    private let isSecure: Bool

    init(isSecure: Bool) { self.isSecure = isSecure }

    func urlSession(
        _ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
        newRequest request: URLRequest
    ) async -> URLRequest? {
        !isSecure || request.url?.scheme == "https" ? request : nil
    }
}
