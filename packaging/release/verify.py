"""Require a complete set of CI packages and include the separately uploaded map in checksums."""
import hashlib
import json
from pathlib import Path
import sys
v, directory = sys.argv[1:]
root=Path(directory)
files={f'Wisla-{v}-{suffix}' for suffix in (
    'windows-x64-setup.exe','windows-x64.zip','macos-arm64.dmg',
    'android-arm64.apk','ios-unsigned.ipa','linux-x86_64.tar.gz','x86_64.AppImage',
    '1_amd64.deb','1.x86_64.rpm','1-x86_64.pkg.tar.zst','container-linux-x86_64.tar.gz')}
files.update({'Wisla-container.sh','Wisla-linux.sh'})
found={p.name for p in root.iterdir() if p.is_file() and p.stat().st_size>0}
if found!=files:
    raise SystemExit(f'Package set mismatch: {found ^ files}')
spec=json.loads(Path('packaging/release/map.json').read_text())
hashes={spec['name']:spec['sha256']}
for name in files:
    with (root/name).open('rb') as f:
        hashes[name]=hashlib.file_digest(f,'sha256').hexdigest()
(root/'SHA256SUMS').write_text(''.join(f'{hashes[name]}  {name}\n' for name in sorted(hashes)))
