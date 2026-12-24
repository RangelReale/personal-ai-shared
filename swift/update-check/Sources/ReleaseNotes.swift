import Foundation

/// The notes of a release without the marks of Markdown, as far as our changelogs use them.
///
/// The text comes from the network, so each pattern stops where it could begin again. None then takes
/// long for an odd text.
public func plainNotes(_ markdown: String, longest: Int = 20_000) -> String {
    var text = markdown.replacing("\r\n", with: "\n")
    if text.unicodeScalars.count > longest { text = String(text.unicodeScalars.prefix(longest)) + "…" }
    text.replace(/^ {0,3}#{1,6} +/.anchorsMatchLineEndings(), with: "")
    text.replace(/^( *)[-*+] +/.anchorsMatchLineEndings()) { "\($0.1)• " }
    text.replace(/!?\[([^\[\]]*)\]\([^()]*\)/) { $0.1 }
    text.replace(/\*\*([^*]+)\*\*/) { $0.1 }
    text.replace(/`([^`]*)`/) { $0.1 }
    return text.trimmingCharacters(in: .whitespacesAndNewlines)
}
