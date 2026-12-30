package com.rangelreale.updatecheck

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

/** What the shared vectors do not cover. */
class ManifestTest {
    private fun manifest(rest: String) =
        """{"schema":1,"version":"1.0.0","url":"https://e.com/r"$rest}"""

    @Test
    fun copiesEveryField() {
        val text = manifest(
            ""","tag":"v1.0.0","published":"2026-12-01T00:00:00Z","notes":"New.","assets":{"android":
            {"name":"a.apk","url":"https://e.com/a.apk","size":3000000000,"sha256":"ABCD","package":"com.example.a"}}""",
        )
        val asset = UpdateAsset(
            key = "android",
            url = "https://e.com/a.apk",
            name = "a.apk",
            size = 3_000_000_000,
            sha256 = "abcd",
            packageName = "com.example.a",
        )
        assertEquals(
            UpdateManifest(
                version = "1.0.0",
                url = "https://e.com/r",
                tag = "v1.0.0",
                published = "2026-12-01T00:00:00Z",
                notes = "New.",
                assets = mapOf("android" to asset),
            ),
            parseManifest(text),
        )
    }

    @Test
    fun ignoresOptionalFieldsOfAnotherType() {
        val text = manifest(
            ""","tag":1,"published":null,"notes":[],"assets":{"android":
            {"name":null,"url":"https://e.com/a","size":-1,"sha256":2,"package":""}}""",
        )
        assertEquals(
            UpdateManifest(
                version = "1.0.0",
                url = "https://e.com/r",
                assets = mapOf("android" to UpdateAsset("android", "https://e.com/a")),
            ),
            parseManifest(text),
        )
    }

    @Test
    fun refusesTextAfterTheObject() {
        assertThrows(ManifestException::class.java) { parseManifest(manifest("") + " more") }
    }

    @Test
    fun refusesDeepNesting() {
        val text = manifest(""","x":""" + "[".repeat(500_000))
        assertThrows(ManifestException::class.java) { parseManifest(text) }
    }

    @Test
    fun buildsTheManifestUrl() {
        assertEquals(
            "https://github.com/owner/app/releases/latest/download/update.json",
            manifestUrl("owner", "app"),
        )
    }
}
