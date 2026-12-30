package com.rangelreale.updatecheck

import java.io.File
import java.time.Instant
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** Runs every case of the shared vectors in `spec/update-check/vectors`, one test per case. */
@RunWith(Parameterized::class)
class VectorsTest(private val file: String, name: String, private val case: JSONObject) {

    @Test
    fun matches() = when (file) {
        "compare" -> compare()
        "manifest" -> manifest()
        "asset" -> asset()
        "due" -> due()
        else -> evaluateCase()
    }

    private fun compare() {
        assertEquals(
            case.orNull("expected"),
            compareVersions(case.getString("a"), case.getString("b"))?.let(Integer::signum),
        )
    }

    private fun manifest() {
        val raw = case.getString("raw")
        if (!case.getBoolean("valid")) {
            assertThrows(ManifestException::class.java) { parseManifest(raw) }
            return
        }
        val manifest = parseManifest(raw)
        assertEquals(case.getString("version"), manifest.version)
        assertEquals(case.getString("url"), manifest.url)
        assertEquals(case.getString("notes"), manifest.notes)
        val keys = case.getJSONArray("asset_keys")
        assertEquals(List(keys.length()) { keys.getString(it) }, manifest.assets.keys.sorted())
        case.optJSONObject("asset_packages")?.let { expected ->
            assertEquals(
                expected.keys().asSequence().associateWith { expected.getString(it) },
                manifest.assets.values.filter { it.packageName != null }
                    .associate { it.key to it.packageName },
            )
        }
    }

    private fun asset() {
        val manifest = JSONObject()
            .put("schema", 1)
            .put("version", "1.0.0")
            .put("url", "https://e.com/r")
            .put("assets", case.getJSONObject("assets"))
        val asset = findAsset(parseManifest(manifest.toString()), platform())
        assertEquals(case.orNull("expected"), asset?.key)
    }

    private fun due() {
        val now = Instant.parse(case.getString("now"))
        assertEquals(case.getBoolean("expected"), isDue(state(), now, trigger()))
    }

    private fun evaluateCase() {
        val manifest = parseManifest(case.getJSONObject("manifest").toString())
        val update =
            evaluate(manifest, case.getString("current"), state(), trigger(), platform())
        val expected = case.orNull("expected") as JSONObject?
        assertEquals(expected?.getString("version"), update?.version)
        assertEquals(expected?.getString("url"), update?.url)
        assertEquals(expected?.orNull("asset_key"), update?.asset?.key)
    }

    private fun platform() = UpdatePlatform(case.getString("os"), case.getString("arch"))

    private fun trigger() = when (val trigger = case.getString("trigger")) {
        "auto" -> Trigger.AUTOMATIC
        "manual" -> Trigger.MANUAL
        else -> error("unknown trigger $trigger")
    }

    private fun state(): UpdateCheckState {
        val state = case.getJSONObject("state")
        return UpdateCheckState(
            enabled = state.getBoolean("enabled"),
            lastCheck = (state.orNull("last_check") as String?)?.let(Instant::parse),
            skippedVersion = state.orNull("skipped_version") as String?,
        )
    }

    companion object {
        // Gradle runs the tests in the module's folder.
        private val vectors = File("../../spec/update-check/vectors")

        @JvmStatic
        @Parameterized.Parameters(name = "{0}: {1}")
        fun cases(): List<Array<Any>> =
            listOf("compare", "manifest", "asset", "due", "evaluate").flatMap { file ->
                val cases = JSONObject(vectors.resolve("$file.json").readText())
                    .getJSONArray("cases")
                check(cases.length() > 0) { "$file.json has no cases" }
                List(cases.length()) {
                    val case = cases.getJSONObject(it)
                    arrayOf(file, case.getString("name"), case)
                }
            }

        /** The value, which must be in the case; a JSON `null` becomes `null`. */
        private fun JSONObject.orNull(key: String): Any? = get(key).takeIf { it != JSONObject.NULL }
    }
}
