/// A version as Semantic Versioning 2.0 writes and orders it. One leading `v` is allowed. What comes
/// after a `+` is checked and then ignored.
struct Version: Comparable {
    private let numbers: [Substring]
    /// Empty for a release.
    private let prerelease: [Substring]

    init?(_ text: String) {
        func parts(_ text: Substring) -> [Substring] { text.split(separator: ".", omittingEmptySubsequences: false) }
        func isPart(_ part: Substring) -> Bool {
            !part.isEmpty && part.utf8.allSatisfy { byte in
                Self.isDigit(byte) || (UInt8(ascii: "a")...UInt8(ascii: "z")).contains(byte | 0x20)
                    || byte == UInt8(ascii: "-")
            }
        }
        func hasLeadingZero(_ part: Substring) -> Bool {
            Self.isNumber(part) && part.utf8.count > 1 && part.first == "0"
        }

        let whole = text.first == "v" || text.first == "V" ? text.dropFirst() : text[...]
        let build = whole.split(separator: "+", maxSplits: 1, omittingEmptySubsequences: false)
        let halves = build[0].split(separator: "-", maxSplits: 1, omittingEmptySubsequences: false)
        numbers = parts(halves[0])
        prerelease = halves.count > 1 ? parts(halves[1]) : []
        guard numbers.count == 3, numbers.allSatisfy(Self.isNumber), prerelease.allSatisfy(isPart),
              !(numbers + prerelease).contains(where: hasLeadingZero),
              build.count == 1 || parts(build[1]).allSatisfy(isPart)
        else { return nil }
    }

    static func == (one: Version, other: Version) -> Bool { one.order(to: other) == 0 }
    static func < (one: Version, other: Version) -> Bool { one.order(to: other) < 0 }

    /// -1, 0 or 1.
    func order(to other: Version) -> Int {
        if let order = zip(numbers, other.numbers).lazy.map(Self.orderOfNumbers).first(where: { $0 != 0 }) {
            return order
        }
        // A release is above its prereleases.
        if prerelease.isEmpty || other.prerelease.isEmpty {
            return Self.order(prerelease.isEmpty ? 1 : 0, other.prerelease.isEmpty ? 1 : 0)
        }
        if let order = zip(prerelease, other.prerelease).lazy.map(Self.orderOfParts).first(where: { $0 != 0 }) {
            return order
        }
        return Self.order(prerelease.count, other.prerelease.count)
    }

    private static func isDigit(_ byte: UInt8) -> Bool { (UInt8(ascii: "0")...UInt8(ascii: "9")).contains(byte) }
    private static func isNumber(_ text: Substring) -> Bool { !text.isEmpty && text.utf8.allSatisfy(isDigit) }

    private static func order<Value: Comparable>(_ one: Value, _ other: Value) -> Int {
        one == other ? 0 : one < other ? -1 : 1
    }

    /// Numbers of any length, without leading zeros.
    private static func orderOfNumbers(_ one: Substring, _ other: Substring) -> Int {
        let lengths = order(one.utf8.count, other.utf8.count)
        return lengths != 0 ? lengths : order(one, other)
    }

    private static func orderOfParts(_ one: Substring, _ other: Substring) -> Int {
        switch (isNumber(one), isNumber(other)) {
        case (true, true): orderOfNumbers(one, other)
        case (true, false): -1
        case (false, true): 1
        case (false, false): order(one, other)
        }
    }
}
