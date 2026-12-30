package com.rangelreale.updatecheck

import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.SocketTimeoutException
import java.net.URI
import java.net.URL
import java.time.Duration
import java.time.Instant

private const val MAX_REDIRECTS = 10

/** What a check needs to know about the app. */
public data class UpdateCheckOptions(
    /** For the User-Agent: `<appName>/<currentVersion>`. */
    val appName: String,
    /** The running version, semver. */
    val currentVersion: String,
    /** `manifestUrl(owner, repo)`, or a `file://` or local URL in tests. */
    val manifestUrl: String,
    /** For the request with its redirects. One stalled step can take as long again. */
    val timeout: Duration = Duration.ofSeconds(15),
    /** Bytes; a larger manifest fails the check. */
    val maxSize: Int = 1024 * 1024,
    /** The platform whose download to pick. */
    val platform: UpdatePlatform = UpdatePlatform.current(),
)

/** How a check ended. Everything but [UpdateAvailable] means "no update". */
public sealed interface CheckOutcome {
    /** Too early or turned off: nothing was fetched. */
    public data object NotDue : CheckOutcome

    /** Already logged; never show it. */
    public data class Failed(val error: UpdateCheckException) : CheckOutcome

    /** The manifest has nothing newer, or the newer version is skipped. */
    public data object UpToDate : CheckOutcome

    /** Tell the user. */
    public data class UpdateAvailable(val update: Update) : CheckOutcome
}

/** A check's outcome and the state to keep. */
public data class CheckResult(
    val outcome: CheckOutcome,
    /** The state to keep: `lastCheck` is set after a manifest was read. */
    val state: UpdateCheckState,
)

/**
 * Runs a check now. It blocks on the network, so call it on a background thread. It never throws:
 * a failure comes back as [CheckOutcome.Failed]. The app keeps the returned state.
 */
public fun check(
    options: UpdateCheckOptions,
    state: UpdateCheckState,
    trigger: Trigger,
    now: Instant = Instant.now(),
): CheckResult {
    if (!isDue(state, now, trigger)) return CheckResult(CheckOutcome.NotDue, state)
    val manifest = try {
        parseManifest(fetch(options))
    } catch (e: UpdateCheckException) {
        logger.warning("update check of ${options.manifestUrl}: ${e.message}")
        return CheckResult(CheckOutcome.Failed(e), state)
    }
    val update = evaluate(manifest, options.currentVersion, state, trigger, options.platform)
    return CheckResult(
        if (update != null) CheckOutcome.UpdateAvailable(update) else CheckOutcome.UpToDate,
        state.copy(lastCheck = now),
    )
}

private fun fetch(options: UpdateCheckOptions): String {
    val deadline = Deadline(options.timeout)
    return try {
        if (options.manifestUrl.startsWith("file:")) {
            File(URI(options.manifestUrl)).inputStream().use { it.readText(options.maxSize, deadline) }
        } else {
            fetchHttp(options, deadline)
        }
    } catch (e: Exception) {
        // Not only IOException: a missing INTERNET permission is a SecurityException, for example.
        throw FetchException(e.toString(), e)
    }
}

/**
 * Follows redirects itself: HttpURLConnection does not go from `http` to `https`, and would start
 * the timeout again at each one.
 */
private fun fetchHttp(options: UpdateCheckOptions, deadline: Deadline): String {
    var url = URL(options.manifestUrl)
    repeat(MAX_REDIRECTS + 1) {
        val connection = url.openConnection() as? HttpURLConnection
            ?: throw IOException("not an http or https URL")
        try {
            connection.instanceFollowRedirects = false
            connection.connectTimeout = deadline.remainingMillis()
            connection.readTimeout = deadline.remainingMillis()
            connection.setRequestProperty(
                "User-Agent",
                "${options.appName}/${options.currentVersion}",
            )
            when (val status = connection.responseCode) {
                in 200..299 ->
                    return connection.inputStream.use { it.readText(options.maxSize, deadline) }
                301, 302, 303, 307, 308 -> {
                    val location = connection.getHeaderField("Location")
                        ?: throw IOException("HTTP status $status without a location")
                    val next = URL(url, location)
                    if (url.protocol == "https" && next.protocol != "https") {
                        throw IOException("redirect from https to ${next.protocol}")
                    }
                    url = next
                }
                else -> throw IOException("HTTP status $status")
            }
        } finally {
            connection.disconnect()
        }
    }
    throw IOException("too many redirects")
}

private fun InputStream.readText(maxSize: Int, deadline: Deadline): String {
    val body = ByteArrayOutputStream()
    val buffer = ByteArray(8 * 1024)
    while (true) {
        val count = read(buffer)
        if (count < 0) return body.toByteArray().toString(Charsets.UTF_8)
        body.write(buffer, 0, count)
        if (body.size() > maxSize) throw IOException("larger than $maxSize bytes")
        deadline.remainingMillis()
    }
}

private class Deadline(timeout: Duration) {
    private val end = System.nanoTime() + timeout.toNanos()

    /** At least 1, because 0 means no timeout to HttpURLConnection. Throws when the time is over. */
    fun remainingMillis(): Int {
        val millis = (end - System.nanoTime()) / 1_000_000
        if (millis <= 0) throw SocketTimeoutException("timeout")
        return millis.coerceAtMost(Int.MAX_VALUE.toLong()).toInt()
    }
}
