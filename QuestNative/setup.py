"""Fetch pinned build dependencies into .tools on Linux x86_64."""
from pathlib import Path
import hashlib
import subprocess
import urllib.request

root = Path(__file__).resolve().parent / '.tools'
root.mkdir(exist_ok=True)
google = 'https://dl.google.com/android/repository/'
maven = 'https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/1.1.65/'
for line in Path(__file__).with_name('checksums.txt').read_text().splitlines():
    expected, name = line.split()
    loader = name.endswith('.aar')
    archive = root / name
    if not archive.exists():
        print('Downloading', name, flush=True)
        urllib.request.urlretrieve((maven if loader else google) + name, archive)
    digest = hashlib.sha256()
    with archive.open('rb') as source:
        for chunk in iter(lambda: source.read(1024**2), b''):
            digest.update(chunk)
    if digest.hexdigest() != expected:
        raise SystemExit(f'Unexpected checksum: {archive}')
    subprocess.run(['unzip','-qo',str(archive),'-d',str(root/'xr' if loader else root)],check=True)
