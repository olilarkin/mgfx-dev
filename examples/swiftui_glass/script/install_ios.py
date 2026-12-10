#!/usr/bin/env python3
"""Sign with an existing development profile, install, and launch on an iPhone."""
import datetime
import fnmatch
import hashlib
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile


def run(*args):
    return subprocess.check_output(args, text=True)


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: install_ios.py app-bundle [device-name-or-UDID]")
    app = Path(sys.argv[1]).resolve()
    requested = sys.argv[2] if len(sys.argv) == 3 else None
    bundle_id = plistlib.loads((app / "Info.plist").read_bytes())["CFBundleIdentifier"]
    with tempfile.TemporaryDirectory(prefix="mgfx-ios-") as temporary:
        output = Path(temporary) / "devices.json"
        subprocess.run(["xcrun", "devicectl", "list", "devices", "--json-output", str(output)], check=True)
        devices = []
        for device in json.loads(output.read_text())["result"]["devices"]:
            properties = device.get("properties", {})
            hardware = properties.get("hardware", device.get("hardwareProperties", {}))
            state = properties.get("state", device.get("deviceProperties", {}))
            if hardware.get("fidelity", hardware.get("reality")) != "physical":
                continue
            if hardware.get("productFamily", hardware.get("deviceType")) != "iPhone":
                continue
            identifiers = (device["identifier"], hardware.get("udid"), state.get("name"))
            if requested and requested not in identifiers:
                continue
            if not requested and state.get("bootState") != "booted":
                continue
            devices.append((hardware["udid"], state.get("name", "iPhone")))
        if len(devices) != 1:
            sys.exit("Connect one iPhone, or pass its name/UDID as the script's argument.")
        udid, name = devices[0]
        identities = dict(re.findall(r'([A-F0-9]{40}) "(Apple Development:[^"]+)"',
                                     run("security", "find-identity", "-v", "-p", "codesigning")))
        profiles = []
        now = datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None)
        directories = (Path.home() / "Library/Developer/Xcode/UserData/Provisioning Profiles",
                       Path.home() / "Library/MobileDevice/Provisioning Profiles")
        for directory in directories:
            for path in directory.glob("*.mobileprovision"):
                decoded = subprocess.run(["security", "cms", "-D", "-i", str(path)],
                                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
                if decoded.returncode:
                    continue
                profile = plistlib.loads(decoded.stdout)
                grants = profile.get("Entitlements", {})
                if (profile["ExpirationDate"] <= now or udid not in profile.get("ProvisionedDevices", [])
                        or "iOS" not in profile.get("Platform", []) or not grants.get("get-task-allow")):
                    continue
                prefix = profile["ApplicationIdentifierPrefix"][0]
                if not fnmatch.fnmatchcase(f"{prefix}.{bundle_id}", grants.get("application-identifier", "")):
                    continue
                for certificate in profile.get("DeveloperCertificates", []):
                    identity = hashlib.sha1(certificate).hexdigest().upper()
                    if identity in identities:
                        profiles.append((profile["ExpirationDate"], path, profile, identity))
        if not profiles:
            sys.exit(f"No installed development profile and signing identity cover {bundle_id} on {name}. "
                     "Configure signing in Xcode and rerun this script.")
        _, profile_path, profile, identity = max(profiles, key=lambda match: match[0])
        prefix = profile["ApplicationIdentifierPrefix"][0]
        entitlements = {
            "application-identifier": f"{prefix}.{bundle_id}",
            "com.apple.developer.team-identifier": profile["TeamIdentifier"][0],
            "get-task-allow": True,
            "keychain-access-groups": [f"{prefix}.{bundle_id}"],
        }
        entitlement_path = Path(temporary) / "entitlements.plist"
        entitlement_path.write_bytes(plistlib.dumps(entitlements))
        shutil.copyfile(profile_path, app / "embedded.mobileprovision")
        print(f"Signing {bundle_id} with {identities[identity]} for {name}", flush=True)
        subprocess.run(["codesign", "--force", "--sign", identity, "--entitlements", str(entitlement_path),
                        str(app)], check=True)
        subprocess.run(["codesign", "--verify", "--strict", str(app)], check=True)
        subprocess.run(["xcrun", "devicectl", "device", "install", "app", "--device", udid, str(app)], check=True)
        launch = subprocess.run(["xcrun", "devicectl", "device", "process", "launch", "--device", udid,
                                 "--terminate-existing", bundle_id])
        if launch.returncode:
            sys.exit("The app was installed, but could not be opened. Check the device error above; "
                     "if the phone is locked, unlock it and open MGFX Glass Lab.")


if __name__ == "__main__":
    main()
