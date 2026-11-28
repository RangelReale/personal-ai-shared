//! Tells an app when a newer release is out, from the `update.json` manifest that
//! personal-ai-rules releases attach. Notify-only and without UI: the app shows its own notice.
//! The contract, shared with the other languages, is `spec/update-check/README.md`.
//!
//! ```no_run
//! use update_check::{Options, State, Trigger, manifest_url};
//!
//! let options = Options::new("myapp", env!("CARGO_PKG_VERSION"), manifest_url("owner", "myapp"));
//! // Blocking: call it from a thread of its own, and persist the returned state.
//! let result = update_check::check(&options, &State::default(), Trigger::Automatic);
//! if let update_check::Outcome::UpdateAvailable(update) = &result.outcome {
//!     println!("{} is out: {}", update.version, update.url);
//! }
//! ```

use std::cmp::Ordering;
use std::collections::BTreeMap;
use std::fmt;
use std::time::{Duration, SystemTime};

#[cfg(feature = "http")]
mod http;
mod version;

#[cfg(feature = "http")]
pub use http::{Options, check, check_at};
pub use version::{compare_versions, is_valid_version};

/// How often an automatic check may fetch.
pub const THROTTLE: Duration = Duration::from_secs(24 * 60 * 60);

/// What the app persists between runs (a config file); the crate takes it and returns the new
/// state, and never stores anything itself.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct State {
    /// Automatic checks on or off; a manual check ignores it.
    pub enabled: bool,
    /// When a manifest was last read; `None` = never.
    pub last_check: Option<SystemTime>,
    /// A version the user chose to skip.
    pub skipped_version: Option<String>,
}

impl Default for State {
    fn default() -> Self {
        Self {
            enabled: true,
            last_check: None,
            skipped_version: None,
        }
    }
}

/// Why a check runs.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Trigger {
    /// At start-up or on a timer: throttled to once in 24 h, honours `enabled` and the skip.
    Automatic,
    /// The user asked: always runs, ignores `enabled` and `skipped_version`.
    Manual,
}

/// The running system, in the manifest's vocabulary.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Platform {
    /// `windows`, `macos`, `linux`, `android` or `ios`.
    pub os: String,
    /// `x86_64`, `aarch64`, `x86` or `universal`.
    pub arch: String,
}

impl Platform {
    /// The platform this build targets.
    pub fn current() -> Self {
        Self {
            os: std::env::consts::OS.to_owned(),
            arch: std::env::consts::ARCH.to_owned(),
        }
    }
}

/// One download from the manifest's assets.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Asset {
    /// The assets key it came from, for example `windows-x86_64`.
    pub key: String,
    /// File name; may be empty.
    pub name: String,
    /// Always an absolute `http` or `https` URL.
    pub url: String,
    /// Bytes, when given.
    pub size: Option<u64>,
    /// Lower-case hex; may be empty.
    pub sha256: String,
}

/// What a release says about itself (`update.json`, schema 1).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Manifest {
    /// The release's version.
    pub version: String,
    /// The release's tag; may be empty.
    pub tag: String,
    /// ISO 8601 UTC, as written; `None` when not given.
    pub published: Option<String>,
    /// Markdown; empty when GitHub generated the notes (link `url` instead).
    pub notes: String,
    /// The release page.
    pub url: String,
    /// Downloads by platform key.
    pub assets: BTreeMap<String, Asset>,
}

/// A newer version the app should tell the user about.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Update {
    /// The new version.
    pub version: String,
    /// Its notes, Markdown; may be empty.
    pub notes: String,
    /// ISO 8601 UTC, as written; `None` when not given.
    pub published: Option<String>,
    /// The release page.
    pub url: String,
    /// The download for this platform, if the release has one.
    pub asset: Option<Asset>,
}

/// Why a check failed. Log it; never show it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Error {
    /// Offline, timeout, HTTP status other than 2xx, too large.
    Fetch(String),
    /// Not a schema 1 manifest.
    Manifest(String),
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Error::Fetch(e) => write!(f, "fetching the manifest failed: {e}"),
            Error::Manifest(e) => write!(f, "bad manifest: {e}"),
        }
    }
}

impl std::error::Error for Error {}

/// How a check ended. Everything but `UpdateAvailable` means "no update".
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Outcome {
    /// Throttled or disabled: nothing was fetched.
    NotDue,
    /// See the error; never show it.
    Failed(Error),
    /// Read the manifest; nothing newer (or the newer one is skipped).
    UpToDate,
    /// Tell the user.
    UpdateAvailable(Update),
}

/// A check's outcome and the state to persist.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CheckResult {
    /// How it ended.
    pub outcome: Outcome,
    /// The state to persist: `last_check` is set after a manifest was read.
    pub state: State,
}

/// Reads `update.json`; an error when it is not a schema 1 manifest.
pub fn parse_manifest(json: &[u8]) -> Result<Manifest, Error> {
    use serde_json::Value;

    let bad = |m: &str| Error::Manifest(m.to_owned());
    let root: Value =
        serde_json::from_slice(json).map_err(|e| Error::Manifest(format!("not JSON: {e}")))?;
    let root = root.as_object().ok_or_else(|| bad("not a JSON object"))?;

    match root.get("schema") {
        Some(Value::Number(n)) if n.as_u64() == Some(1) => {}
        _ => return Err(bad("unsupported schema")),
    }
    let version = root
        .get("version")
        .and_then(Value::as_str)
        .filter(|v| is_valid_version(v))
        .ok_or_else(|| bad("missing or invalid version"))?;
    let url = http_url(root.get("url")).ok_or_else(|| bad("missing or invalid url"))?;
    let text = |key: &str| {
        root.get(key)
            .and_then(Value::as_str)
            .unwrap_or_default()
            .to_owned()
    };

    let mut assets = BTreeMap::new();
    if let Some(Value::Object(list)) = root.get("assets") {
        for (key, value) in list {
            let Some(a) = value.as_object() else { continue };
            let Some(url) = http_url(a.get("url")) else {
                continue;
            };
            let asset = Asset {
                key: key.clone(),
                name: a
                    .get("name")
                    .and_then(Value::as_str)
                    .unwrap_or_default()
                    .to_owned(),
                url,
                size: a.get("size").and_then(Value::as_u64),
                sha256: a
                    .get("sha256")
                    .and_then(Value::as_str)
                    .unwrap_or_default()
                    .to_ascii_lowercase(),
            };
            assets.insert(key.clone(), asset);
        }
    }

    Ok(Manifest {
        version: version.to_owned(),
        tag: text("tag"),
        published: root
            .get("published")
            .and_then(Value::as_str)
            .map(str::to_owned),
        notes: text("notes"),
        url,
        assets,
    })
}

/// An absolute `http` or `https` URL with a host, or `None`.
fn http_url(value: Option<&serde_json::Value>) -> Option<String> {
    let url = value?.as_str()?;
    if url.chars().any(|c| c.is_whitespace() || c.is_control()) {
        return None;
    }
    let lower = url.to_ascii_lowercase();
    let rest = lower
        .strip_prefix("https://")
        .or_else(|| lower.strip_prefix("http://"))?;
    let authority = rest.split(['/', '?', '#']).next().unwrap_or_default();
    let host_port = authority.rsplit('@').next().unwrap_or_default();
    let host = if host_port.starts_with('[') {
        host_port.split_inclusive(']').next().unwrap_or_default()
    } else {
        host_port.split(':').next().unwrap_or_default()
    };
    (!host.is_empty()).then(|| url.to_owned())
}

/// The asset for a platform: `<os>-<arch>`, then `macos-universal` on macOS, then `<os>`.
pub fn find_asset<'a>(manifest: &'a Manifest, platform: &Platform) -> Option<&'a Asset> {
    let mut keys = vec![format!("{}-{}", platform.os, platform.arch)];
    if platform.os == "macos" {
        keys.push("macos-universal".to_owned());
    }
    keys.push(platform.os.clone());
    keys.iter().find_map(|k| manifest.assets.get(k))
}

/// Whether a check should fetch at all (24 h throttle, `enabled`, manual bypass).
pub fn is_due(state: &State, now: SystemTime, trigger: Trigger) -> bool {
    if trigger == Trigger::Manual {
        return true;
    }
    if !state.enabled {
        return false;
    }
    match state.last_check {
        None => true,
        // An error means the last check is later than now: the clock moved back.
        Some(last) => now.duration_since(last).map_or(true, |d| d >= THROTTLE),
    }
}

/// The update to show for a read manifest, or `None` (not newer, skipped, invalid current).
pub fn evaluate(
    manifest: &Manifest,
    current_version: &str,
    state: &State,
    trigger: Trigger,
    platform: &Platform,
) -> Option<Update> {
    let Some(newer) = compare_versions(&manifest.version, current_version) else {
        log::warn!(
            "cannot compare versions {} and {current_version}",
            manifest.version
        );
        return None;
    };
    if newer != Ordering::Greater {
        return None;
    }
    if trigger == Trigger::Automatic
        && let Some(skipped) = state.skipped_version.as_deref().filter(|s| !s.is_empty())
        && compare_versions(&manifest.version, skipped).is_some_and(|o| o != Ordering::Greater)
    {
        log::info!("version {} is skipped", manifest.version);
        return None;
    }
    Some(Update {
        version: manifest.version.clone(),
        notes: manifest.notes.clone(),
        published: manifest.published.clone(),
        url: manifest.url.clone(),
        asset: find_asset(manifest, platform).cloned(),
    })
}

/// `https://github.com/<owner>/<repo>/releases/latest/download/update.json`
pub fn manifest_url(owner: &str, repo: &str) -> String {
    format!("https://github.com/{owner}/{repo}/releases/latest/download/update.json")
}
