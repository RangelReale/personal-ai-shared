#!/usr/bin/env python3
"""Download the .ipa of a GitHub release, sign it for development and install it on a device.

Usage: install_ipa.py [--repo OWNER/NAME] [--tag TAG] [--ipa FILE] [--device NAME|UDID]
                      [--profile FILE] [--identity SHA1] [--asset GLOB] [--keep DIR]

Defaults: the repository of the current directory, its latest release, the only connected
physical device, and a provisioning profile and Apple Development identity that fit them.
"""

import argparse
import datetime
import fnmatch
import glob
import hashlib
import json
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile

PROFILE_DIRS = [
    "~/Library/Developer/Xcode/UserData/Provisioning Profiles",
    "~/Library/MobileDevice/Provisioning Profiles",
]


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, text=True, capture_output=True, **kw).stdout


def die(msg):
    sys.exit(f"install-ipa: {msg}")


def download_ipa(repo, tag, pattern, dest):
    view = ["gh", "release", "view"] + ([tag] if tag else []) + ["--json", "tagName,assets"]
    if repo:
        view += ["-R", repo]
    info = json.loads(run(view))
    names = [a["name"] for a in info["assets"] if fnmatch.fnmatch(a["name"], pattern)]
    if not names:
        die(f"release {info['tagName']} has no asset matching {pattern}")
    if len(names) > 1:
        die(f"several assets match {pattern}: {', '.join(names)}; pass --asset")
    dl = ["gh", "release", "download", info["tagName"], "-p", names[0], "-D", dest, "--clobber"]
    if repo:
        dl += ["-R", repo]
    run(dl)
    print(f"downloaded {names[0]} from release {info['tagName']}")
    return os.path.join(dest, names[0])


def pick_device(want):
    out = tempfile.mktemp(suffix=".json")
    run(["xcrun", "devicectl", "list", "devices", "--json-output", out])
    with open(out) as f:
        devices = json.load(f)["result"]["devices"]
    os.unlink(out)
    found = []
    for d in devices:
        hw, props = d.get("hardwareProperties", {}), d.get("deviceProperties", {})
        if hw.get("reality") != "physical":
            continue
        udid, name = hw.get("udid", ""), props.get("name", "")
        ok = d.get("connectionProperties", {}).get("tunnelState") != "unavailable"
        if want:
            if want in (udid, name, d.get("identifier")):
                return udid, name
        elif ok:
            found.append((udid, name))
    if want:
        die(f"no physical device named {want}")
    if len(found) != 1:
        listing = ", ".join(n for _, n in found) or "none"
        die(f"need exactly one connected device, found: {listing}; pass --device")
    return found[0]


def load_profile(path):
    data = run(["security", "cms", "-D", "-i", path])
    return plistlib.loads(data.encode())


def pick_profile(path, bundle_id, udid):
    now = datetime.datetime.now(datetime.timezone.utc)
    paths = [path] if path else [p for d in PROFILE_DIRS
                                 for p in glob.glob(os.path.join(os.path.expanduser(d), "*.*provision*"))]
    best = None
    for p in paths:
        try:
            prof = load_profile(p)
        except subprocess.CalledProcessError:
            continue
        ents = prof.get("Entitlements", {})
        appid = ents.get("application-identifier", "")
        prefix, _, pat = appid.partition(".")
        if prof["ExpirationDate"].replace(tzinfo=datetime.timezone.utc) < now:
            continue
        if not (prof.get("ProvisionsAllDevices") or udid in prof.get("ProvisionedDevices", [])):
            continue
        if not fnmatch.fnmatch(bundle_id, pat):
            continue
        if not ents.get("get-task-allow"):
            continue  # a distribution profile; development signing needs a development one
        score = 2 if pat == bundle_id else 1
        if not best or score > best[0]:
            best = (score, p, prof, prefix)
    if not best:
        die(f"no development profile covers {bundle_id} on device {udid}. "
            "Open any iOS project in Xcode with automatic signing, pick your team and this "
            "device, and build once: Xcode then creates a team wildcard profile.")
    return best[1:]


def pick_identity(prof, want):
    certs = {hashlib.sha1(c).hexdigest().upper() for c in prof.get("DeveloperCertificates", [])}
    for line in run(["security", "find-identity", "-v", "-p", "codesigning"]).splitlines():
        parts = line.split()
        if len(parts) > 2 and parts[1] in certs and (not want or want.upper() == parts[1]):
            return parts[1], line.split('"')[1]
    die("no signing identity in the keychain matches the profile's certificates")


def entitlements_for(prof, prefix, bundle_id):
    ents = dict(prof["Entitlements"])
    full = f"{prefix}.{bundle_id}"
    ents["application-identifier"] = full
    if "keychain-access-groups" in ents:
        ents["keychain-access-groups"] = [full if g.endswith("*") else g
                                          for g in ents["keychain-access-groups"]]
    # Drop wildcard values the app cannot claim (for example an iCloud container list).
    return {k: v for k, v in ents.items() if v != "*" and v != [f"{prefix}.*"]}


def sign(app, identity, ents_path, profile_path):
    shutil.copy(profile_path, os.path.join(app, "embedded.mobileprovision"))
    nested = []
    for root, dirs, files in os.walk(app):
        for n in dirs + files:
            if n.endswith((".framework", ".dylib", ".appex", ".xpc")):
                nested.append(os.path.join(root, n))
    # Sign the deepest bundles first: an outer signature seals what is inside it.
    for p in sorted(nested, key=lambda x: -x.count(os.sep)):
        if p.endswith(".appex"):
            print(f"warning: {os.path.relpath(p, app)} is signed with the app's entitlements; "
                  "an extension with its own bundle id may refuse to launch")
            run(["codesign", "-f", "-s", identity, "--entitlements", ents_path, p])
        else:
            run(["codesign", "-f", "-s", identity, p])
    run(["codesign", "-f", "-s", identity, "--entitlements", ents_path, app])
    run(["codesign", "--verify", "--deep", "--strict", app])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--repo")
    ap.add_argument("--tag")
    ap.add_argument("--ipa", help="a local .ipa instead of a release download")
    ap.add_argument("--asset", default="*.ipa")
    ap.add_argument("--device")
    ap.add_argument("--profile")
    ap.add_argument("--identity", help="SHA-1 of the signing identity")
    ap.add_argument("--keep", help="folder to keep the signed .app in")
    a = ap.parse_args()

    work = tempfile.mkdtemp(prefix="install-ipa-")
    ipa = a.ipa or download_ipa(a.repo, a.tag, a.asset, os.path.join(work, "dl"))
    unpacked = os.path.join(work, "app")
    run(["ditto", "-x", "-k", ipa, unpacked])
    apps = glob.glob(os.path.join(unpacked, "Payload", "*.app"))
    if len(apps) != 1:
        die("the .ipa does not hold exactly one Payload/*.app")
    app = apps[0]
    with open(os.path.join(app, "Info.plist"), "rb") as f:
        info = plistlib.load(f)
    bundle_id = info["CFBundleIdentifier"]
    version = info.get("CFBundleShortVersionString", "?")

    udid, dev_name = pick_device(a.device)
    profile_path, prof, prefix = pick_profile(a.profile, bundle_id, udid)
    ident_hash, ident_name = pick_identity(prof, a.identity)
    print(f"app      {bundle_id} {version}")
    print(f"device   {dev_name} ({udid})")
    print(f"profile  {prof['Name']} ({os.path.basename(profile_path)})")
    print(f"identity {ident_name}")

    ents_path = os.path.join(work, "entitlements.plist")
    with open(ents_path, "wb") as f:
        plistlib.dump(entitlements_for(prof, prefix, bundle_id), f)
    sign(app, ident_hash, ents_path, profile_path)
    print("signed")

    # A device on Wi-Fi often drops the first connection; try three times.
    for attempt in range(1, 4):
        r = subprocess.run(["xcrun", "devicectl", "device", "install", "app",
                            "--device", udid, app], text=True, capture_output=True)
        if r.returncode == 0:
            break
        print(f"install attempt {attempt} failed")
        if attempt == 3:
            die(f"devicectl install failed:\n{r.stderr[-2000:]}\n"
                "Unlock the device and keep it awake, or connect it by cable.")
    if a.keep:
        os.makedirs(a.keep, exist_ok=True)
        shutil.copytree(app, os.path.join(a.keep, os.path.basename(app)), dirs_exist_ok=True)
    shutil.rmtree(work)
    print(f"installed {bundle_id} {version} on {dev_name}")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as e:
        die(f"{' '.join(map(str, e.cmd))} failed:\n{e.stderr or e.stdout or ''}")
