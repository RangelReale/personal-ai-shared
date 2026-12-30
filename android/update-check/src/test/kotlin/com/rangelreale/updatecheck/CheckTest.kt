package com.rangelreale.updatecheck

import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.time.Duration
import java.time.Instant
import kotlin.concurrent.thread
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

private const val MANIFEST =
    """{"schema":1,"version":"1.3.0","url":"https://e.com/r","assets":{"android":{"url":"https://e.com/a.apk"}}}"""

/** [check] against a local server and a file. */
class CheckTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val server = FakeServer()
    private val now = Instant.parse("2026-12-30T12:00:00Z")
    private val state = UpdateCheckState()

    @After
    fun stop() = server.close()

    private fun options(url: String, version: String = "1.2.0") = UpdateCheckOptions(
        appName = "app",
        currentVersion = version,
        manifestUrl = url,
        timeout = Duration.ofSeconds(1),
        platform = UpdatePlatform("android", "aarch64"),
    )

    private fun run(path: String) =
        check(options(server.base + path), state, Trigger.AUTOMATIC, now)

    private fun assertFetchFails(path: String, reason: String) {
        val result = run(path)
        val error = (result.outcome as CheckOutcome.Failed).error
        assertTrue("$error", error is FetchException && reason in error.message!!)
        assertEquals(state, result.state)
    }

    @Test
    fun findsAnUpdateAndSetsLastCheck() {
        val result = run("/update.json")
        val update = (result.outcome as CheckOutcome.UpdateAvailable).update
        assertEquals("1.3.0", update.version)
        assertEquals("https://e.com/a.apk", update.downloadUrl)
        assertEquals(state.copy(lastCheck = now), result.state)
        assertEquals("app/1.2.0", server.userAgent)
    }

    @Test
    fun followsRedirects() {
        assertTrue(run("/redirect").outcome is CheckOutcome.UpdateAvailable)
    }

    @Test
    fun upToDateStillSetsLastCheck() {
        val options = options(server.base + "/update.json", version = "1.3.0")
        assertEquals(
            CheckResult(CheckOutcome.UpToDate, state.copy(lastCheck = now)),
            check(options, state, Trigger.AUTOMATIC, now),
        )
    }

    @Test
    fun notDueFetchesNothing() {
        val recent = state.copy(lastCheck = now.minusSeconds(60))
        assertEquals(
            CheckResult(CheckOutcome.NotDue, recent),
            check(options(server.base + "/update.json"), recent, Trigger.AUTOMATIC, now),
        )
        assertEquals(0, server.requests)
    }

    @Test
    fun badManifestFailsAndKeepsTheState() {
        val result = run("/bad")
        assertTrue((result.outcome as CheckOutcome.Failed).error is ManifestException)
        assertEquals(state, result.state)
    }

    @Test
    fun errorStatusFails() = assertFetchFails("/missing", "404")

    @Test
    fun largeManifestFails() = assertFetchFails("/big", "larger than")

    @Test
    fun redirectLoopFails() = assertFetchFails("/loop", "too many redirects")

    @Test(timeout = 2_500)
    fun silentServerTimesOut() = assertFetchFails("/slow", "SocketTimeout")

    @Test(timeout = 2_500)
    fun tricklingServerTimesOut() = assertFetchFails("/trickle", "SocketTimeout")

    @Test
    fun stoppedServerFails() {
        server.close()
        assertFetchFails("/update.json", "ConnectException")
    }

    @Test
    fun invalidUrlFails() {
        val result = check(options("nonsense"), state, Trigger.MANUAL, now)
        assertTrue((result.outcome as CheckOutcome.Failed).error is FetchException)
    }

    @Test
    fun readsAFile() {
        val file = folder.newFile("update.json").apply { writeText(MANIFEST) }
        val result = check(options("file://${file.path}"), state, Trigger.MANUAL, now)
        assertTrue(result.outcome is CheckOutcome.UpdateAvailable)
    }

    @Test
    fun currentPlatformIsAndroid() {
        assertEquals("android", UpdatePlatform.current().os)
    }
}

private class FakeServer : AutoCloseable {
    private val socket = ServerSocket(0, 50, InetAddress.getByName("127.0.0.1"))
    val base = "http://127.0.0.1:${socket.localPort}"

    @Volatile
    var userAgent = ""

    @Volatile
    var requests = 0

    init {
        thread(isDaemon = true) {
            while (!socket.isClosed) {
                val client = runCatching { socket.accept() }.getOrNull() ?: break
                requests++
                // A client that gave up closes the connection while the answer is written.
                thread(isDaemon = true) { runCatching { client.use(::serve) } }
            }
        }
    }

    private fun serve(client: Socket) {
        val lines = generateSequence(client.getInputStream().bufferedReader()::readLine)
            .takeWhile { it.isNotEmpty() }.toList()
        lines.firstOrNull { it.startsWith("User-Agent:", ignoreCase = true) }
            ?.let { userAgent = it.substringAfter(':').trim() }

        val out = client.getOutputStream()
        fun respond(status: String, body: String = "", header: String = "") {
            val head = "HTTP/1.1 $status\r\nContent-Length: ${body.length}\r\n" +
                "Connection: close\r\n$header\r\n"
            out.write((head + body).toByteArray())
        }
        when (lines.first().split(' ')[1]) {
            "/update.json" -> respond("200 OK", MANIFEST)
            "/redirect" -> respond("302 Found", header = "Location: /update.json\r\n")
            "/loop" -> respond("302 Found", header = "Location: /loop\r\n")
            "/bad" -> respond("200 OK", "<html>Not Found</html>")
            "/big" -> respond("200 OK", " ".repeat(2 * 1024 * 1024))
            "/slow" -> Thread.sleep(5_000)
            "/trickle" -> {
                out.write("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n".toByteArray())
                repeat(100) {
                    out.write(' '.code)
                    Thread.sleep(100)
                }
            }
            else -> respond("404 Not Found", "missing")
        }
    }

    override fun close() = socket.close()
}
