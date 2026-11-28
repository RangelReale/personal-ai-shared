//! Fetching the manifest (feature `http`).

use std::io::Read;
use std::time::{Duration, SystemTime};

use crate::{
    CheckResult, Error, Outcome, Platform, State, Trigger, evaluate, is_due, parse_manifest,
};

/// What a check needs to know about the app.
#[derive(Debug, Clone)]
pub struct Options {
    /// For the User-Agent: `<app_name>/<current_version>`.
    pub app_name: String,
    /// The running version, semver.
    pub current_version: String,
    /// `manifest_url(owner, repo)`, or a `file://` or local URL in tests.
    pub manifest_url: String,
    /// The whole request, redirects included.
    pub timeout: Duration,
    /// Bytes; a larger manifest fails the check.
    pub max_size: u64,
    /// The platform whose download to pick; `None` = `Platform::current()`.
    pub platform: Option<Platform>,
}

impl Options {
    /// The defaults of the contract: 15 s timeout, 1 MiB limit, this platform.
    pub fn new(
        app_name: impl Into<String>,
        current_version: impl Into<String>,
        manifest_url: impl Into<String>,
    ) -> Self {
        Self {
            app_name: app_name.into(),
            current_version: current_version.into(),
            manifest_url: manifest_url.into(),
            timeout: Duration::from_secs(15),
            max_size: 1024 * 1024,
            platform: None,
        }
    }
}

/// Runs a check now: blocking, so call it from a thread of its own. Persist the returned state.
pub fn check(options: &Options, state: &State, trigger: Trigger) -> CheckResult {
    check_at(options, state, trigger, SystemTime::now())
}

/// [`check`] with the time now given, for tests.
pub fn check_at(
    options: &Options,
    state: &State,
    trigger: Trigger,
    now: SystemTime,
) -> CheckResult {
    let result = |outcome| CheckResult {
        outcome,
        state: state.clone(),
    };
    if !is_due(state, now, trigger) {
        return result(Outcome::NotDue);
    }
    let manifest = match fetch(options).and_then(|body| parse_manifest(&body)) {
        Ok(m) => m,
        Err(e) => {
            log::warn!("update check of {}: {e}", options.manifest_url);
            return result(Outcome::Failed(e));
        }
    };
    let new_state = State {
        last_check: Some(now),
        ..state.clone()
    };
    let platform = options.platform.clone().unwrap_or_else(Platform::current);
    let outcome = match evaluate(
        &manifest,
        &options.current_version,
        state,
        trigger,
        &platform,
    ) {
        Some(update) => Outcome::UpdateAvailable(update),
        None => Outcome::UpToDate,
    };
    CheckResult {
        outcome,
        state: new_state,
    }
}

fn fetch(options: &Options) -> Result<Vec<u8>, Error> {
    let fail = |e: &dyn std::fmt::Display| Error::Fetch(e.to_string());
    if let Some(path) = file_path(&options.manifest_url) {
        let file = std::fs::File::open(path).map_err(|e| fail(&e))?;
        let mut body = Vec::new();
        file.take(options.max_size + 1)
            .read_to_end(&mut body)
            .map_err(|e| fail(&e))?;
        if body.len() as u64 > options.max_size {
            return Err(fail(&"the manifest is too large"));
        }
        return Ok(body);
    }
    let agent: ureq::Agent = ureq::Agent::config_builder()
        .user_agent(format!("{}/{}", options.app_name, options.current_version))
        .timeout_global(Some(options.timeout))
        .build()
        .into();
    let mut response = agent
        .get(&options.manifest_url)
        .call()
        .map_err(|e| fail(&e))?;
    response
        .body_mut()
        .with_config()
        .limit(options.max_size)
        .read_to_vec()
        .map_err(|e| fail(&e))
}

/// The local path of a `file://` URL (no percent-decoding), or `None`.
fn file_path(url: &str) -> Option<&str> {
    let path = url.strip_prefix("file://")?;
    // file:///C:/x on Windows names C:/x.
    let bytes = path.as_bytes();
    if bytes.len() > 2 && bytes[0] == b'/' && bytes[1].is_ascii_alphabetic() && bytes[2] == b':' {
        return Some(&path[1..]);
    }
    Some(path)
}
