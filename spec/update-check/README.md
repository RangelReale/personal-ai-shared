# update-check: contract

A notify-only client that tells an app's users when a newer release is out. It reads the
`update.json` manifest that personal-ai-rules' `release-publish.yml` attaches to each release
(`update-manifest: true`; schema in personal-ai-rules
`plugins/personal-rules/reference/update-manifest.schema.json`). It never downloads or installs
anything and has no UI: it returns data, and the app shows its own notice.

Every language implements the steps below and runs the vectors in `vectors/`.

## Inputs

- **current version**: the running app's version, semver (`1.2.0`, `v1.2.0`, `1.3.0-rc.1`).
- **manifest URL**: `https://github.com/<owner>/<repo>/releases/latest/download/update.json`
  (a helper builds it from owner and repo). Overridable, for tests (`file://`, a local server).
- **state**, which the module takes and returns and the app persists (QSettings, a config file):
  - `enabled` (bool, default true): automatic checks on or off;
  - `last_check` (UTC time or empty): the last time a manifest was fetched and read;
  - `skipped_version` (string or empty): a version the user chose to skip.
- **trigger**: `auto` (at start-up or on a timer) or `manual` (the user asked).
- **platform**: `os` (`windows`, `macos`, `linux`, `android`, `ios`) and `arch` (`x86_64`,
  `aarch64`, `x86`, `universal`), taken from the running system. A release's Android and iOS
  downloads have the keys `android` and `ios`, which step 7 finds through `<os>`.

## Steps

1. **Due?** A `manual` check always runs. An `auto` check runs only when `enabled` is true and
   `last_check` is empty, more than 24 hours before now, or later than now (the clock moved
   back). A check that does not run returns *not due* and fetches nothing.
2. **Fetch** the manifest with GET, following redirects (GitHub answers with a redirect to its
   CDN), with a `User-Agent` of the app's name and version only (`favdir/1.2.0`), a timeout
   (15 s), and a size limit (1 MiB). Any failure (offline, timeout, HTTP status other than 2xx,
   too large) ends the check as *failed*.
3. **Read** the JSON. Ignore fields this contract does not name. The manifest is *failed* when:
   - it is not a JSON object;
   - `schema` is not the integer `1` (a future major change is refused silently);
   - `version` is missing or not a valid version (see "Versions");
   - `url` is missing or not an absolute `http`/`https` URL.

   `notes` (Markdown; may be empty), `published` (ISO 8601 UTC) and `tag` are optional for the
   client. An entry of `assets` is dropped (not the whole manifest) when its `url` is not an
   absolute `http`/`https` URL; `name`, `size` and `sha256` are copied when present.
4. After a manifest has been read, set `last_check` to now. A failed fetch or read leaves the
   state as it was, so an offline app tries again at its next start.
5. **Newer?** No update unless the manifest's version is greater than the current version.
6. **Skipped?** For an `auto` check, no update when `skipped_version` is set and the manifest's
   version is not greater than it. A `manual` check ignores `skipped_version` (and `enabled`).
7. **Asset**: look up, in order, `<os>-<arch>`, then `macos-universal` (on macOS only), then
   `<os>`. None found: there is no asset, and the app links the release `url`.
8. Result: *update available* with `version`, `notes`, `published`, `url` and the asset (key,
   name, url, size, sha256) if any; otherwise *up to date*, *not due* or *failed*. An app treats
   everything but *update available* as "no update". Failures are logged, never shown.

## Versions

Semantic Versioning 2.0 precedence, after stripping one leading `v` or `V`:
`MAJOR.MINOR.PATCH` (non-negative integers without leading zeros), an optional `-prerelease` of
dot-separated identifiers, and optional `+build` metadata, which is ignored. A prerelease is lower
than its release (`1.0.0-rc.1` < `1.0.0`); prerelease identifiers compare numerically when both
are numbers, as ASCII text otherwise, a number is lower than text, and a shorter list is lower
when all earlier identifiers are equal. Anything else (`1.2`, `dev`, empty) is invalid: an invalid
current version or manifest version means no update (logged).

## Vectors

`vectors/*.json`, each an object with a `cases` array; every case has a `name`.

- `compare.json`: `a`, `b`, `expected` (`-1`, `0`, `1`, or `null` when either is invalid).
- `manifest.json`: `raw` (the manifest text), `valid` (bool), and for valid ones `version`,
  `url`, `notes` and `asset_keys` (sorted keys of the assets kept).
- `asset.json`: `assets` (an `assets` object as in the manifest), `os`, `arch`, `expected` (the
  key chosen, or `null`).
- `due.json`: `state`, `now`, `trigger`, `expected` (bool).
- `evaluate.json`: `current`, `manifest` (object), `state`, `trigger`, `os`, `arch`, and
  `expected`: `null` for no update, or `{version, url, asset_key}` (`asset_key` may be `null`).

Times are ISO 8601 UTC strings; an empty `last_check` is `null`.
