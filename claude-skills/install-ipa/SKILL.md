---
name: install-ipa
description: Download the .ipa from a GitHub release (latest by default), sign it with the user's Apple development certificate and provisioning profile, and install it on their connected iPhone or iPad. Use when the user asks to install, sideload or put a release's iOS app on their device, in any repository whose GitHub releases carry an .ipa (signed or unsigned).
---

# Install a release's .ipa on a device

Run the bundled script from the repository's folder (or pass `--repo OWNER/NAME`):

```sh
python3 -I "${CLAUDE_SKILL_DIR}/install_ipa.py" [options]
```

It downloads the release's `.ipa` with `gh`, picks the device, profile and identity, re-signs the
app with development entitlements, and installs it with `xcrun devicectl`. It prints what it chose.

Options, all optional:

- `--repo OWNER/NAME`: another repository; default is the current folder's.
- `--tag vX.Y.Z`: a release other than the latest.
- `--asset GLOB`: which asset when the release has several `.ipa` files.
- `--ipa FILE`: sign and install a local `.ipa` instead of downloading.
- `--device NAME|UDID`: needed when more than one physical device is connected.
- `--profile FILE`, `--identity SHA1`: override the automatic choice.

How it chooses:

- **Device**: the one connected physical device in `xcrun devicectl list devices`.
- **Profile**: an unexpired development profile from Xcode's profile folders that lists the device
  and whose app ID matches the bundle ID; an exact app ID beats a wildcard (`TEAM.*`).
- **Identity**: the keychain signing identity whose certificate is in that profile (an
  `Apple Development` one, never `Developer ID`).

When it fails:

- **No profile covers the app or device**: ask the user to open any iOS project in Xcode with
  automatic signing, choose their team and the device, and build once; Xcode then makes a team
  wildcard profile. A new device must first be registered in that team.
- **Install fails on a connection error**: the script retries three times. Ask the user to unlock
  the device and keep it awake, or to connect it by cable, then run it again.
- **App installed but will not open ("Untrusted Developer")**: on the device, Settings > General >
  VPN & Device Management, trust the developer.
- **App uses capabilities a wildcard profile lacks** (push, iCloud, app groups): it needs an
  explicit App ID profile for its bundle ID; pass it with `--profile`.

Report the version installed, the device, and any warning the script printed.
