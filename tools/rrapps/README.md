# rrapps

<img src="resources/rrapps-256.png" width="64" align="right" alt="">

A tray app (the menu bar on macOS) that lists my apps, shows which version of each is installed
and which is the latest, and installs or upgrades one with a click. It runs on Windows and macOS.

![The rrapps window on Windows, with four upgrades waiting](docs/screenshot.png)

- **Finds the apps by itself.** It lists the repositories of the GitHub owners in Settings
  (`RangelReale` and `rrgmc` at first) and keeps those whose newest release carries
  `update.json`, the manifest that personal-ai-rules' release workflow attaches
  (`update-manifest: true`). Each release stream counts on its own: `vX.Y.Z` tags, and every
  `<prefix>/vX.Y.Z` (so the tools of personal-ai-shared, rrapps included, show up too).
  Reading a few hundred repositories takes a while: until the list is in, the window shows how
  far it is (*Read 150 of 348 repositories · 3 of 8 release files*), and a later refresh shows a
  small bar beside the status line. With no token or nothing found, it says so instead.
- **Installed versions**, best effort: on Windows from Apps > Installed apps (the Uninstall
  registry keys), on macOS from `/Applications` and `~/Applications`. It matches the app's name,
  then the repository's; for anything else, use **… > Match installed app…** on its row. The
  scan runs in the background, so a slow computer's window does not freeze.
- **Upgrade or Install** downloads the file for this computer into rrapps' cache folder (not your
  Downloads), checks its size and SHA-256 against `update.json`, and opens it: the Windows setup
  runs (and asks for elevation), the macOS disk image is mounted and its volume opens in Finder.
  Finish the install there; rrapps notices the new version within a minute, then ejects the disk
  image and deletes the download.
- **Phone and other-platform apps** (Android, iOS, or a Windows-only app on a Mac) are listed
  under **Other platforms** with the platforms they are for, and no install button: their row's
  **…** menu has the release page and each platform's download link (to open an APK on a phone).
- **Repositories without update check**: a repository set up with personal-ai-rules
  (`.github/personal-rules.yml`) but with no `update.json` is listed under **Without update
  check**, with its latest release's version and the platforms its files are for (an `.apk` is
  Android), and no install button. Every row from such a repository shows its stage (early,
  established) after the name.
- **Local clones**: **Scan Folder for Clones…** (the File menu on macOS, the tray menu everywhere)
  asks for a folder, such as `<your projects folder>`, and looks in it and its subfolders (six
  levels down) for git clones of the listed repositories: a folder with a `.git` folder whose
  `origin` is `github.com/<owner>/<repo>` (https, ssh, or an ssh host alias such as
  `github.com-work`) for an owner in Settings. It runs in the background, does not enter a
  clone, a link, a hidden folder, or `node_modules`, `build`, `target`, `dist` and the like, and
  runs no git. A cloned repository's rows say *cloned* (the tooltip has the folders), and their
  **…** menu has **Open folder**. rrapps remembers the folders and scans them again at start,
  from **Rescan Clone Folders**, and when Settings > Local clones or the owners change; removing
  every folder there forgets every clone.
- **Each row** shows one version and a coloured line under it: *✓ Up to date*, *Update
  available* (with the installed and the new version), *Not installed*, or what the release is
  for, with the release's age.
- **Icons**: each row shows its app's icon, found in the repository by rules written for how my
  projects keep them (`resources/<app>.ico`, `icon/<app>-256.png`, `apps/<app>/icons/`,
  Android's `mipmap-*/ic_launcher.png`...; see `src/core/IconRules.h`). The tree is read again
  only when a new release comes out.
- **Tray**: a red dot on the icon while upgrades wait, one notification per new version
  (Windows), and **Upgrade <app> to <version>** right in the tray menu. Closing the window keeps
  rrapps in the tray; it can start at sign-in (Settings).

It only reads from GitHub. It never installs anything without the click, and never runs a file
whose checksum does not match.

## GitHub access

Private repositories need a token. In Settings, either:

- give each owner a **fine-grained personal access token** with read-only **Contents** and
  **Metadata** for all of that owner's repositories (select the owner, **Set token…**). A
  fine-grained token reaches one user or organisation, so RangelReale and rrgmc need one each;
  or
- leave the GitHub CLI's token in use (`gh auth token`, on by default), if `gh` is signed in.

Tokens are kept in Windows Credential Manager (`rrapps:github-token:<owner>`) or the macOS login
keychain (service `rrapps`), never in the settings.

Each refresh (hourly by default, and **Refresh** / F5) costs about 11 GraphQL points per 50
repositories of the 5000 an hour.

## Build

Qt comes from `cpp/`'s setup script, into `$QT_ROOT` or `cpp/.qt/`. Run from `tools/rrapps/`:

```sh
pwsh ../../cpp/scripts/setup.ps1   # or: sh ../../cpp/scripts/setup.sh
cmake --preset windows             # or macos
cmake --build --preset windows -j 4
ctest --preset windows
```

Or with [Task](https://taskfile.dev): `task build`, `task test`, `task run` (with scratch
settings and cache in the build folder), `task package`, `task icons`, `task screenshot`.

The icon is drawn in `src/ui/Icons.cpp`; `task icons` regenerates `resources/rrapps.ico`,
`rrapps.icns` and `rrapps-256.png` from it. `task screenshot` runs a real refresh with scratch
settings and writes `docs/screenshot.png`.

## Release

rrapps is a tool of personal-ai-shared ([tools/README.md](../README.md)): its version is the tag
`rrapps/vX.Y.Z`, and `.github/workflows/tool-rrapps.yml` builds, tests, signs and publishes it.

1. Move `changelog.d/` fragments into a `## [X.Y.Z] - <date>` section of `CHANGELOG.md`
   (`chore(rrapps): release vX.Y.Z`) and merge it.
2. `git tag -a rrapps/vX.Y.Z -m "rrapps vX.Y.Z"` on master and push the tag.

The macOS job needs the `release` environment's secrets (`MACOS_CERTIFICATE_P12`,
`MACOS_CERTIFICATE_PASSWORD`, `NOTARY_API_KEY`, `NOTARY_API_KEY_ID`, `NOTARY_API_ISSUER`), and
the environment must admit `rrapps/v*` tags. The Windows setup is not signed.

## Author

Rangel Reale <realerangel@gmail.com>
