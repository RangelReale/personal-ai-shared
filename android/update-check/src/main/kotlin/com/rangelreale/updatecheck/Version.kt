package com.rangelreale.updatecheck

/**
 * Semantic Versioning 2.0 precedence: negative, zero or positive as [a] is lower than, equal to or
 * higher than [b], or `null` when either is invalid. One leading `v` or `V` is stripped, and build
 * metadata is ignored.
 */
public fun compareVersions(a: String, b: String): Int? {
    val x = Version.parse(a) ?: return null
    val y = Version.parse(b) ?: return null
    return x.compareTo(y)
}

/** Whether [version] is valid semver, after one leading `v` or `V`. */
public fun isValidVersion(version: String): Boolean = Version.parse(version) != null

/** Numbers stay text without leading zeros, so they can have any length. */
private class Version(
    private val core: List<String>,
    /** Empty for a release. */
    private val prerelease: List<String>,
) : Comparable<Version> {

    override fun compareTo(other: Version): Int {
        for ((x, y) in core.zip(other.core)) {
            val c = compareNumbers(x, y)
            if (c != 0) return c
        }
        if (prerelease.isEmpty() || other.prerelease.isEmpty()) {
            // A release is higher than its prereleases.
            return prerelease.isEmpty().compareTo(other.prerelease.isEmpty())
        }
        for ((x, y) in prerelease.zip(other.prerelease)) {
            val c = compareIdentifiers(x, y)
            if (c != 0) return c
        }
        return prerelease.size.compareTo(other.prerelease.size)
    }

    companion object {
        fun parse(text: String): Version? {
            val version = if (text.startsWith('v') || text.startsWith('V')) text.drop(1) else text
            val build = version.substringAfter('+', missingDelimiterValue = "0")
            if (!build.split('.').all(::isIdentifier)) return null
            val rest = version.substringBefore('+')

            val core = rest.substringBefore('-').split('.')
            if (core.size != 3 || !core.all { isDigits(it) && !hasLeadingZero(it) }) return null
            val prerelease = if ('-' in rest) rest.substringAfter('-').split('.') else emptyList()
            val valid = prerelease.all { isIdentifier(it) && !(isDigits(it) && hasLeadingZero(it)) }
            return if (valid) Version(core, prerelease) else null
        }

        private fun isDigits(s: String) = s.isNotEmpty() && s.all { it in '0'..'9' }

        private fun isIdentifier(s: String) =
            s.isNotEmpty() && s.all { it in '0'..'9' || it in 'a'..'z' || it in 'A'..'Z' || it == '-' }

        private fun hasLeadingZero(digits: String) = digits.length > 1 && digits[0] == '0'

        /** Without leading zeros, the longer number is larger. */
        private fun compareNumbers(a: String, b: String): Int =
            if (a.length != b.length) a.length.compareTo(b.length) else a.compareTo(b)

        private fun compareIdentifiers(a: String, b: String): Int {
            val aIsNumber = isDigits(a)
            val bIsNumber = isDigits(b)
            return when {
                aIsNumber && bIsNumber -> compareNumbers(a, b)
                aIsNumber -> -1 // a number is lower than text
                bIsNumber -> 1
                else -> a.compareTo(b)
            }
        }
    }
}
