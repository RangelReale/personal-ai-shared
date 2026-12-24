import Foundation
import Testing
@testable import UpdateCheck

/// The test vectors in `spec/update-check/vectors`.
struct VectorTests {
    private struct Cases<Case: Decodable>: Decodable { let cases: [Case] }

    private func content(_ name: String) throws -> Data {
        var root = URL(filePath: #filePath)
        for _ in 1...4 { root.deleteLastPathComponent() }
        return try Data(contentsOf: root.appending(path: "spec/update-check/vectors/\(name).json"))
    }

    private func cases<Case: Decodable>(_ name: String, as type: Case.Type = Case.self) throws -> [Case] {
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .iso8601
        let cases = try decoder.decode(Cases<Case>.self, from: content(name)).cases
        #expect(!cases.isEmpty)
        return cases
    }

    /// The part of a vector file that holds a manifest, as text again.
    private func texts(_ name: String, _ key: String) throws -> [String] {
        let root = try #require(try JSONSerialization.jsonObject(with: content(name)) as? [String: Any])
        return try #require(root["cases"] as? [[String: Any]]).map {
            String(decoding: try JSONSerialization.data(withJSONObject: try #require($0[key])), as: UTF8.self)
        }
    }

    private struct Comparison: Decodable { let name, a, b: String; let expected: Int? }

    @Test func compare() throws {
        for item in try cases("compare", as: Comparison.self) {
            let a = Version(item.a), b = Version(item.b)
            let order = a.flatMap { a in b.map(a.order) }
            #expect(order == item.expected, "\(item.name)")
        }
    }

    private struct Reading: Decodable {
        let name, raw: String
        let valid: Bool
        let version, url, notes: String?
        let asset_keys: [String]?
    }

    @Test func manifest() throws {
        for item in try cases("manifest", as: Reading.self) {
            let manifest = UpdateManifest(item.raw)
            #expect((manifest != nil) == item.valid, "\(item.name)")
            #expect(manifest?.version == item.version, "\(item.name)")
            #expect(manifest?.url.absoluteString == item.url, "\(item.name)")
            #expect(manifest?.notes == item.notes, "\(item.name)")
            #expect(manifest?.assets.keys.sorted() == item.asset_keys, "\(item.name)")
        }
    }

    private struct Picking: Decodable { let name, os, arch: String; let expected: String? }

    @Test func asset() throws {
        for (item, assets) in zip(try cases("asset", as: Picking.self), try texts("asset", "assets")) {
            let text = #"{"schema": 1, "version": "1.0.0", "url": "https://e.com/r", "assets": \#(assets)}"#
            let manifest = try #require(UpdateManifest(text), "\(item.name)")
            #expect(manifest.asset(for: UpdatePlatform(os: item.os, arch: item.arch))?.key == item.expected, "\(item.name)")
        }
    }

    private struct Due: Decodable {
        let name, trigger: String
        let state: UpdateCheckState
        let now: Date
        let expected: Bool
    }

    @Test func due() throws {
        for item in try cases("due", as: Due.self) {
            let trigger = try #require(UpdateTrigger(rawValue: item.trigger))
            #expect(item.state.isDue(trigger, at: item.now) == item.expected, "\(item.name)")
        }
    }

    private struct Evaluation: Decodable {
        struct Expected: Decodable { let version, url: String; let asset_key: String? }
        let name, current, trigger, os, arch: String
        let state: UpdateCheckState
        let expected: Expected?
    }

    @Test func evaluate() throws {
        for (item, text) in zip(try cases("evaluate", as: Evaluation.self), try texts("evaluate", "manifest")) {
            let update = Update(
                try #require(UpdateManifest(text)), currentVersion: item.current, state: item.state,
                trigger: try #require(UpdateTrigger(rawValue: item.trigger)),
                platform: UpdatePlatform(os: item.os, arch: item.arch))
            #expect(update?.version == item.expected?.version, "\(item.name)")
            #expect(update?.url.absoluteString == item.expected?.url, "\(item.name)")
            #expect(update?.asset?.key == item.expected?.asset_key, "\(item.name)")
        }
    }
}
