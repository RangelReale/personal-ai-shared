package com.rangelreale.updatecheck

import android.os.Build
import java.net.URI
import java.net.URISyntaxException
import java.time.Duration
import java.time.Instant
import java.util.logging.Logger
import org.json.JSONException
import org.json.JSONObject
import org.json.JSONTokener

/** Android writes java.util.logging to its log. Unlike android.util.Log, it works in JVM tests. */
internal val logger: Logger = Logger.getLogger("update-check")

private val THROTTLE: Duration = Duration.ofHours(24)

/**
 * What the app keeps between runs. The module takes it and returns the new state, and never stores
 * anything itself.
 */
public data class UpdateCheckState(
    /** Automatic checks on or off. A manual check ignores it. */
    val enabled: Boolean = true,
    /** When a manifest was last read; `null` = never. */
    val lastCheck: Instant? = null,
    /** A version the user chose to skip. */
    val skippedVersion: String? = null,
)

/** Why a check runs. */
public enum class Trigger {
    /** At start-up or on a timer: at most once in 24 hours, and honors `enabled` and the skip. */
    AUTOMATIC,

    /** The user asked: always runs, and ignores `enabled` and `skippedVersion`. */
    MANUAL,
}

/** A system, in the manifest's vocabulary. */
public data class UpdatePlatform(
    /** `windows`, `macos`, `linux`, `android` or `ios`. */
    val os: String,
    /** `x86_64`, `aarch64`, `x86` or `universal`. */
    val arch: String,
) {
    public companion object {
        /** This device: `android`, and the first ABI that it supports. */
        public fun current(): UpdatePlatform {
            // The list is null in JVM tests.
            val abi = Build.SUPPORTED_ABIS.orEmpty().firstOrNull().orEmpty()
            return UpdatePlatform("android", if (abi == "arm64-v8a") "aarch64" else abi)
        }
    }
}

/** One download from the manifest's assets. */
public data class UpdateAsset(
    /** The key in `assets`, for example `android`. */
    val key: String,
    /** Always an absolute `http` or `https` URL. */
    val url: String,
    /** File name; may be empty. */
    val name: String = "",
    /** Bytes, when given. */
    val size: Long? = null,
    /** Lower-case hex; may be empty. */
    val sha256: String = "",
    /** The Android package name (`package`), when given. */
    val packageName: String? = null,
)

/** What a release says about itself (`update.json`, schema 1). */
public data class UpdateManifest(
    /** The release's version, always valid. */
    val version: String,
    /** The release page. */
    val url: String,
    /** The release's tag; may be empty. */
    val tag: String = "",
    /** ISO 8601 UTC, as written; `null` when not given. */
    val published: String? = null,
    /** Markdown; may be empty. */
    val notes: String = "",
    /** Downloads by key. */
    val assets: Map<String, UpdateAsset> = emptyMap(),
)

/** A newer version that the app should tell the user about. */
public data class Update(
    /** The new version. */
    val version: String,
    /** The release page. */
    val url: String,
    /** Markdown; may be empty. */
    val notes: String = "",
    /** ISO 8601 UTC, as written; `null` when not given. */
    val published: String? = null,
    /** The download for this platform, if the release has one. */
    val asset: UpdateAsset? = null,
) {
    /** The download for this platform, else the release page. */
    val downloadUrl: String get() = asset?.url ?: url
}

/** Why a check failed. Log it; never show it. */
public sealed class UpdateCheckException(message: String, cause: Throwable? = null) :
    Exception(message, cause)

/** Offline, timeout, HTTP status other than 2xx, or too large. */
public class FetchException(message: String, cause: Throwable? = null) :
    UpdateCheckException("fetching the manifest failed: $message", cause)

/** Not a schema 1 manifest. */
public class ManifestException(message: String, cause: Throwable? = null) :
    UpdateCheckException("bad manifest: $message", cause)

/** Reads the text of an `update.json`. */
@Throws(ManifestException::class)
public fun parseManifest(json: String): UpdateManifest {
    val root = parseObject(json)
    if (root.opt("schema") != 1) throw ManifestException("unsupported schema")
    val version = (root.opt("version") as? String)?.takeIf(::isValidVersion)
        ?: throw ManifestException("missing or invalid version")
    val url = httpUrl(root.opt("url")) ?: throw ManifestException("missing or invalid url")

    val assets = LinkedHashMap<String, UpdateAsset>()
    val list = root.opt("assets") as? JSONObject ?: JSONObject()
    for (key in list.keys()) {
        val entry = list.opt(key) as? JSONObject ?: continue
        assets[key] = UpdateAsset(
            key = key,
            url = httpUrl(entry.opt("url")) ?: continue,
            name = entry.text("name"),
            // A number with a fraction is a Double, and is left out.
            size = when (val size = entry.opt("size")) {
                is Int -> size.toLong()
                is Long -> size
                else -> null
            }?.takeIf { it >= 0 },
            sha256 = entry.text("sha256").lowercase(),
            packageName = entry.text("package").ifEmpty { null },
        )
    }
    return UpdateManifest(
        version = version,
        url = url,
        tag = root.text("tag"),
        published = root.opt("published") as? String,
        notes = root.text("notes"),
        assets = assets,
    )
}

private fun parseObject(json: String): JSONObject {
    val value = try {
        val tokener = JSONTokener(json)
        // The parser stops after the first value, so look for text after it.
        tokener.nextValue().also {
            if (tokener.nextClean() != '\u0000') throw ManifestException("text after the JSON")
        }
    } catch (e: JSONException) {
        throw ManifestException("not JSON", e)
    } catch (e: StackOverflowError) {
        // The parser calls itself for each level and has no limit.
        throw ManifestException("nested too deeply", e)
    }
    return value as? JSONObject ?: throw ManifestException("not a JSON object")
}

/** The value when it is a string. `optString` would also convert other types. */
private fun JSONObject.text(key: String): String = opt(key) as? String ?: ""

/** The value when it is an absolute `http` or `https` URL with a host. */
private fun httpUrl(value: Any?): String? {
    if (value !is String) return null
    val uri = try {
        URI(value)
    } catch (_: URISyntaxException) {
        return null
    }
    val isHttp = uri.scheme.equals("http", ignoreCase = true) ||
        uri.scheme.equals("https", ignoreCase = true)
    return value.takeIf { isHttp && !uri.host.isNullOrEmpty() }
}

/** The asset for a platform: `<os>-<arch>`, then `macos-universal` on macOS, then `<os>`. */
public fun findAsset(manifest: UpdateManifest, platform: UpdatePlatform): UpdateAsset? =
    manifest.assets["${platform.os}-${platform.arch}"]
        ?: manifest.assets["macos-universal"].takeIf { platform.os == "macos" }
        ?: manifest.assets[platform.os]

/** Whether a check should fetch at all: the 24 hours, `enabled`, and the manual bypass. */
public fun isDue(state: UpdateCheckState, now: Instant, trigger: Trigger): Boolean {
    if (trigger == Trigger.MANUAL) return true
    if (!state.enabled) return false
    val last = state.lastCheck ?: return true
    // A last check later than now means that the clock moved back.
    return last > now || Duration.between(last, now) >= THROTTLE
}

/** The update to show for a manifest, or `null` (not newer, skipped, or an invalid current version). */
public fun evaluate(
    manifest: UpdateManifest,
    currentVersion: String,
    state: UpdateCheckState,
    trigger: Trigger,
    platform: UpdatePlatform,
): Update? {
    val newer = compareVersions(manifest.version, currentVersion)
    if (newer == null) {
        logger.warning("cannot compare versions ${manifest.version} and $currentVersion")
        return null
    }
    if (newer <= 0) return null
    if (trigger == Trigger.AUTOMATIC) {
        // An invalid skipped version is ignored.
        val overSkipped = state.skippedVersion?.let { compareVersions(manifest.version, it) }
        if (overSkipped != null && overSkipped <= 0) {
            logger.info("version ${manifest.version} is skipped")
            return null
        }
    }
    return Update(
        version = manifest.version,
        url = manifest.url,
        notes = manifest.notes,
        published = manifest.published,
        asset = findAsset(manifest, platform),
    )
}

/** `https://github.com/<owner>/<repo>/releases/latest/download/update.json` */
public fun manifestUrl(owner: String, repo: String): String =
    "https://github.com/$owner/$repo/releases/latest/download/update.json"
