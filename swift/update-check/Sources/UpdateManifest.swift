import Foundation

/// What a release says about itself, in its `update.json`.
public struct UpdateManifest: Equatable, Sendable {
    /// One download of a release.
    public struct Asset: Equatable, Sendable {
        /// The system that it is for, such as `macos`.
        public let key: String
        public let url: URL
        public let name: String?
        public let size: Int?
        public let sha256: String?
    }

    public let version: String
    /// The page of the release.
    public let url: URL
    /// Markdown. Can be empty.
    public let notes: String
    public let published: String?
    public let assets: [String: Asset]

    /// Nil for a text that isn't a manifest of schema 1.
    public init?(_ text: String) {
        guard let content = try? JSONDecoder().decode(Content.self, from: Data(text.utf8)), content.schema == 1,
              Version(content.version) != nil, let url = Self.webAddress(content.url)
        else { return nil }
        version = content.version
        self.url = url
        notes = content.notes ?? ""
        published = content.published
        assets = content.assets.reduce(into: [:]) { assets, entry in
            guard let asset = entry.value.value, let url = Self.webAddress(asset.url) else { return }
            assets[entry.key] = Asset(
                key: entry.key, url: url, name: asset.name, size: asset.size, sha256: asset.sha256)
        }
    }

    /// The download for a system: the one for its processor, then the universal one of macOS, then the
    /// one for every processor.
    public func asset(for platform: UpdatePlatform) -> Asset? {
        let universal = platform.os == "macos" ? ["macos-universal"] : []
        return (["\(platform.os)-\(platform.arch)"] + universal + [platform.os]).lazy.compactMap { assets[$0] }.first
    }

    /// Whether this version is above the other one. Nil when the other one isn't a version.
    public func isNewer(than other: String) -> Bool? {
        guard let own = Version(version), let other = Version(other) else { return nil }
        return own > other
    }

    private static func webAddress(_ text: String) -> URL? {
        guard let url = URL(string: text, encodingInvalidCharacters: false),
              ["http", "https"].contains(url.scheme?.lowercased()), url.host()?.isEmpty == false
        else { return nil }
        return url
    }

    private struct Content: Decodable {
        let schema: Int
        let version: String
        let url: String
        let notes: String?
        let published: String?
        let assets: [String: Readable<File>]

        private enum CodingKeys: String, CodingKey { case schema, version, url, notes, published, assets }

        init(from decoder: any Decoder) throws {
            let values = try decoder.container(keyedBy: CodingKeys.self)
            schema = try values.decode(Int.self, forKey: .schema)
            version = try values.decode(String.self, forKey: .version)
            url = try values.decode(String.self, forKey: .url)
            // A manifest stays good without what comes from here on.
            notes = try? values.decode(String.self, forKey: .notes)
            published = try? values.decode(String.self, forKey: .published)
            assets = (try? values.decode([String: Readable<File>].self, forKey: .assets)) ?? [:]
        }
    }

    private struct File: Decodable {
        let url: String
        let name: String?
        let size: Int?
        let sha256: String?

        private enum CodingKeys: String, CodingKey { case url, name, size, sha256 }

        init(from decoder: any Decoder) throws {
            let values = try decoder.container(keyedBy: CodingKeys.self)
            url = try values.decode(String.self, forKey: .url)
            name = try? values.decode(String.self, forKey: .name)
            size = try? values.decode(Int.self, forKey: .size)
            sha256 = (try? values.decode(String.self, forKey: .sha256))?.lowercased()
        }
    }

    /// Nil for a value that can't be read.
    private struct Readable<Value: Decodable>: Decodable {
        let value: Value?
        init(from decoder: any Decoder) throws { value = try? Value(from: decoder) }
    }
}

/// A system, in the words of a manifest.
public struct UpdatePlatform: Equatable, Sendable {
    /// Such as `macos` or `ios`.
    public let os: String
    /// Such as `aarch64` or `x86_64`.
    public let arch: String

    public init(os: String, arch: String) {
        self.os = os
        self.arch = arch
    }

    public static var current: UpdatePlatform {
        #if os(iOS)
        let os = "ios"
        #else
        let os = "macos"
        #endif
        #if arch(arm64)
        return UpdatePlatform(os: os, arch: "aarch64")
        #else
        return UpdatePlatform(os: os, arch: "x86_64")
        #endif
    }
}
