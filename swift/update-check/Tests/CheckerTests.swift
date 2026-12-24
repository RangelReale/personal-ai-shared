import Foundation
import Network
import Testing
@testable import UpdateCheck

/// Answers each request with a fixed text, on this Mac.
private final class Server: Sendable {
    let port: UInt16
    private let listener: NWListener
    private let requests: AsyncStream<String>
    private let seen: AsyncStream<String>.Continuation

    /// `answer` gets the path, and returns the whole answer, or nil to stay silent.
    init(_ answer: @escaping @Sendable (String) -> String?) async throws {
        let parameters = NWParameters.tcp
        parameters.requiredLocalEndpoint = .hostPort(host: "127.0.0.1", port: .any)
        let listener = try NWListener(using: parameters)
        let (requests, seen) = AsyncStream.makeStream(of: String.self)
        self.listener = listener
        self.requests = requests
        self.seen = seen
        listener.newConnectionHandler = { connection in
            connection.start(queue: .global())
            connection.receive(minimumIncompleteLength: 1, maximumLength: 65536) { data, _, _, _ in
                let request = String(decoding: data ?? Data(), as: UTF8.self)
                seen.yield(request)
                let path = request.split(separator: " ").dropFirst().first.map(String.init) ?? ""
                guard let text = answer(path) else { return }
                connection.send(content: Data(text.utf8), isComplete: true, completion: .contentProcessed { _ in })
            }
        }
        let (states, state) = AsyncStream.makeStream(of: NWListener.State.self)
        listener.stateUpdateHandler = { state.yield($0) }
        listener.start(queue: .global())
        for await state in states {
            if case .ready = state { break }
            if case .failed(let error) = state { throw error }
        }
        port = try #require(listener.port?.rawValue)
    }

    func stop() async -> [String] {
        listener.cancel()
        seen.finish()
        var all: [String] = []
        for await request in requests { all.append(request) }
        return all
    }
}

private func answer(_ body: String, status: String = "200 OK", headers: [String] = []) -> String {
    (["HTTP/1.1 \(status)", "Content-Length: \(body.utf8.count)", "Connection: close"] + headers)
        .joined(separator: "\r\n") + "\r\n\r\n" + body
}

struct CheckerTests {
    private let manifest = #"{"schema": 1, "version": "1.3.0", "url": "https://e.com/r", "notes": "New."}"#
    private let now = Date(timeIntervalSince1970: 1_800_000_000)

    private func checker(_ address: String, current: String = "1.2.0", timeout: TimeInterval = 20) throws -> UpdateChecker {
        UpdateChecker(
            appName: "app", currentVersion: current, manifest: try #require(URL(string: address)), timeout: timeout,
            largest: 4096)
    }

    @Test func findsAVersionBehindARedirect() async throws {
        let manifest = manifest
        let server = try await Server { path in
            path == "/latest" ? answer("", status: "302 Found", headers: ["Location: /cdn", "Set-Cookie: a=b"]) : answer(manifest)
        }
        let result = await (try checker("http://127.0.0.1:\(server.port)/latest"))
            .check(UpdateCheckState(), .automatic, now: now)
        guard case .available(let update) = result.outcome else {
            Issue.record("\(result.outcome)")
            return
        }
        #expect(update.version == "1.3.0" && update.notes == "New." && update.downloadURL == update.url)
        #expect(result.state == UpdateCheckState(lastCheck: now))
        #expect(result.manifest == manifest)
        let requests = await server.stop()
        #expect(requests.count == 2)
        for request in requests {
            #expect(request.contains("\r\nUser-Agent: app/1.2.0\r\n"))
            #expect(request.contains("\r\nAccept-Language: en\r\n"))
            #expect(!request.contains("Cookie"))
        }
    }

    @Test func remembersACheckThatFoundNothing() async throws {
        let manifest = manifest
        let server = try await Server { _ in answer(manifest) }
        let result = await (try checker("http://127.0.0.1:\(server.port)/", current: "1.3.0"))
            .check(UpdateCheckState(), .automatic, now: now)
        #expect(result.outcome == .upToDate && result.state.lastCheck == now)
        _ = await server.stop()
    }

    @Test func asksNothingBeforeItIsDue() async throws {
        let server = try await Server { _ in nil }
        let state = UpdateCheckState(lastCheck: now.addingTimeInterval(-3600))
        let result = await (try checker("http://127.0.0.1:\(server.port)/")).check(state, .automatic, now: now)
        #expect(result == .init(outcome: .notDue, state: state))
        #expect(await server.stop().isEmpty)
    }

    @Test func aFailureKeepsTheState() async throws {
        let server = try await Server { path in
            switch path {
            case "/missing": answer("", status: "404 Not Found")
            case "/odd": answer("<html>")
            case "/large": answer(String(repeating: " ", count: 4097))
            // Without a length, so only counting shows that it is too large.
            case "/unsaid": "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + String(repeating: " ", count: 4097)
            default: nil
            }
        }
        let problems: [(String, UpdateChecker.Problem)] = [
            ("/missing", .status(404)), ("/odd", .noManifest), ("/large", .tooLarge), ("/unsaid", .tooLarge),
        ]
        let state = UpdateCheckState(skippedVersion: "1.0.0")
        for (path, problem) in problems {
            let result = await (try checker("http://127.0.0.1:\(server.port)\(path)")).check(state, .manual, now: now)
            #expect(result == .init(outcome: .failed(problem), state: state), "\(path)")
        }
        let silent = await (try checker("http://127.0.0.1:\(server.port)/silent", timeout: 0.5))
            .check(state, .manual, now: now)
        #expect(silent.outcome == .failed(.noAnswer))
        _ = await server.stop()
    }

    @Test func readsAFile() async throws {
        let file = FileManager.default.temporaryDirectory.appending(path: "update-check-\(UUID().uuidString).json")
        try Data(manifest.utf8).write(to: file)
        defer { try? FileManager.default.removeItem(at: file) }
        let result = await (try checker(file.absoluteString)).check(UpdateCheckState(), .manual, now: now)
        #expect(result.manifest == manifest)
    }

    @Test func notesLoseTheirMarks() {
        let notes = "### Added\r\n\r\n- **File > Settings…** has `a page`, see [here](https://example.com).\n- Two\n"
        #expect(plainNotes(notes) == "Added\n\n• File > Settings… has a page, see here.\n• Two")
        #expect(plainNotes("") == "")
    }

    @Test(.timeLimit(.minutes(1)), arguments: ["[", "[](", "**", "`", "**a", " ", "#", "- "])
    func oddNotesTakeNoTime(_ part: String) {
        let notes = plainNotes(String(repeating: part, count: 1_000_000 / part.count))
        #expect(notes.unicodeScalars.count <= 20_001)
    }
}
