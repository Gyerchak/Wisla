"""Check the native artifacts, attached regional packs and immutable shared base maps."""
import hashlib
import json
from pathlib import Path
import sys

version, directory, draft_file, shared_file = sys.argv[1:]
root = Path(directory)
files = {f'Wisla-{version}-{suffix}' for suffix in (
    'windows-x64-setup.exe', 'windows-x64.zip', 'macos-arm64.dmg',
    'android-arm64.apk', 'ios-unsigned.ipa', 'linux-x86_64.tar.gz', 'x86_64.AppImage',
    '1_amd64.deb', '1.x86_64.rpm', '1-x86_64.pkg.tar.zst', 'container-linux-x86_64.tar.gz')}
files.update({'Wisla-container.sh', 'Wisla-linux.sh'})
found = {p.name for p in root.iterdir() if p.is_file() and p.stat().st_size > 0}
if found != files:
    raise SystemExit(f'Package set mismatch: {found ^ files}')


def read(path):
    return json.loads(Path(path).read_bytes())


def check(assets, name, item):
    remote = assets.get(name, {})
    if (remote.get("size") != item["bytes"] or remote.get("digest") != "sha256:" + item["sha256"]
            or remote.get("state") != "uploaded"):
        raise SystemExit(f"Missing or unverified map {name}")


draft = read(draft_file)
shared = read(shared_file)
if not draft['draft'] or draft['tag_name'] != 'v' + version:
    raise SystemExit("Require the matching draft")
if shared['draft'] or shared['tag_name'] != 'v0.4.0':
    raise SystemExit("Shared maps must use the published 0.4.0 edition")
base = {item["name"]: item for item in shared["assets"]}
provinces = read("national/provinces.json")
if {item["code"] for item in provinces} != {f"{i:02}" for i in range(2, 33, 2)} or len(provinces) != 16:
    raise SystemExit("Expected one map for each of the 16 provinces")
for item in [read("packaging/release/map.json"), read("landscape/pack.json"), *provinces]:
    check(base, item.get("filename", item["name"]), item)

attached = {item["name"]: item for item in draft["assets"]}
catalogue = {item["id"] for item in read("territory/catalog.json")}
published = read("territory/ready.json")
if len(catalogue) != 69 or not published or not published.keys() <= catalogue:
    raise SystemExit("Unexpected atlas source catalogue")
hashes = {}
for key, item in published.items():
    name = key + '.wcity'
    check(attached, name, item)
    hashes[name] = item["sha256"]
for name in files:
    with (root/name).open('rb') as f:
        hashes[name] = hashlib.file_digest(f, 'sha256').hexdigest()
(root/'SHA256SUMS').write_text(''.join(f'{hashes[name]}  {name}\n' for name in sorted(hashes)))
