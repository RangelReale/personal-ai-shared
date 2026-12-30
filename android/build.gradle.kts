plugins {
    alias(libs.plugins.android.library) apply false
}

// The version comes from the release tag, never from source. JitPack sets VERSION to the tag
// (v0.1.0); a local build can pass -PlibVersion=0.1.0.
val libVersion = ((findProperty("libVersion") as String?) ?: System.getenv("VERSION") ?: "0.0.0")
    .removePrefix("v")

subprojects {
    // JitPack serves each module as com.github.RangelReale.personal-ai-shared:<module>:<tag>;
    // while there is only one, as com.github.RangelReale:personal-ai-shared:<tag>.
    group = "com.github.RangelReale.personal-ai-shared"
    version = libVersion
}
