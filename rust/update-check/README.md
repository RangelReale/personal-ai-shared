# update-check (Rust)

Tells an app when a newer release is out, from the `update.json` its releases attach. The
contract is [`spec/update-check`](../../spec/update-check/README.md); this crate implements it.

```toml
[dependencies]
update-check = { git = "https://github.com/RangelReale/personal-ai-shared", tag = "v0.2.0" }
```

- Feature `http` (default): `check()` fetches with [ureq](https://crates.io/crates/ureq) and
  rustls. It blocks, so run it on a thread of its own. Without the feature
  (`default-features = false`) the crate reads and evaluates a manifest the app fetched itself
  (`parse_manifest`, `is_due`, `evaluate`).
- The crate stores nothing: the app persists `State` (`enabled`, `last_check`, `skipped_version`)
  and saves the state each check returns.
- `Platform::current()` is the build's target (`std::env::consts`), so an Android or iOS build
  picks the release's `android` or `ios` download.

```rust
use std::sync::mpsc;
use update_check::{Options, Outcome, State, Trigger, manifest_url};

let options = Options::new("myapp", env!("CARGO_PKG_VERSION"), manifest_url("owner", "myapp"));
let state = State::default(); // load it from the app's settings
let (tx, rx) = mpsc::channel();
std::thread::spawn(move || {
    let _ = tx.send(update_check::check(&options, &state, Trigger::Automatic));
});

// Later, on the UI thread:
if let Ok(result) = rx.try_recv() {
    // save result.state
    if let Outcome::UpdateAvailable(update) = result.outcome {
        // Offer update.asset's url (the download for this platform) or update.url (the
        // release page), "Skip this version" (state.skipped_version) and "Later".
    }
}
```

Checks: `cargo test -p update-check` runs the spec vectors and `check()` against a local server.
