#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Downloads the Rust crates Elvind adds to Chromium (rust-crates.txt).

Each crate is downloaded once from crates.io into the cache folder, checked
against the sha256 in the list and unpacked into
third_party/rust/chromium_crates_io/vendor/<name>-v<epoch>, as Chromium's
own tool (gnrt vendor) does. The GN rules for them come from
patches/elvind/adblock-rust-crates.patch.

Usage: fetch-rust-crates.py <chromium src> <rust-crates.txt> <cache folder>
"""

import hashlib
import io
import os
import shutil
import sys
import tarfile
import urllib.request

URL = 'https://static.crates.io/crates/{name}/{name}-{version}.crate'


def epoch(version):
    """Chromium's folder suffix: 1.2.3 -> v1, 0.13.5 -> v0_13."""
    major, minor = version.split('.')[:2]
    return f'v{major}' if major != '0' else f'v0_{minor}'


def read_list(path):
    crates = []
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if line:
                name, version, sha256 = line.split()
                crates.append((name, version, sha256.lower()))
    return crates


def installed_version(folder):
    cargo = os.path.join(folder, 'Cargo.toml')
    if not os.path.exists(cargo):
        return None
    with open(cargo, encoding='utf-8') as f:
        in_package = False
        for line in f:
            line = line.strip()
            if line.startswith('['):
                in_package = line == '[package]'
            elif in_package and line.startswith('version'):
                return line.split('=', 1)[1].strip().strip('"')
    return None


def download(name, version, sha256, cache):
    path = os.path.join(cache, f'{name}-{version}.crate')
    if os.path.exists(path):
        with open(path, 'rb') as f:
            data = f.read()
        if hashlib.sha256(data).hexdigest() == sha256:
            return data
    url = URL.format(name=name, version=version)
    print(f'Downloading {url}')
    request = urllib.request.Request(url, headers={'User-Agent': 'elvind-build'})
    with urllib.request.urlopen(request, timeout=60) as response:
        data = response.read()
    digest = hashlib.sha256(data).hexdigest()
    if digest != sha256:
        raise SystemExit(f'{name} {version}: sha256 {digest} does not match '
                         f'the list ({sha256})')
    os.makedirs(cache, exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)
    return data


def unpack(data, name, version, dest):
    prefix = f'{name}-{version}/'
    tmp = dest + '.tmp'
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:gz') as tar:
        for member in tar.getmembers():
            if not member.name.startswith(prefix):
                raise SystemExit(f'{name}: unexpected path {member.name}')
            rel = member.name[len(prefix):]
            if not rel:
                continue
            parts = rel.split('/')
            if '..' in parts or rel.startswith('/') or ':' in rel:
                raise SystemExit(f'{name}: unsafe path {member.name}')
            target = os.path.join(tmp, *parts)
            if member.isdir():
                os.makedirs(target, exist_ok=True)
            elif member.isfile():
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with tar.extractfile(member) as src, open(target, 'wb') as out:
                    shutil.copyfileobj(src, out)
            # Links and other entries are skipped.
    # Chromium's vendored crates carry an empty checksum file.
    with open(os.path.join(tmp, '.cargo-checksum.json'), 'w',
              encoding='utf-8', newline='\n') as f:
        f.write('{"files":{}}\n')
    shutil.rmtree(dest, ignore_errors=True)
    os.rename(tmp, dest)


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    src, list_file, cache = sys.argv[1:]
    vendor = os.path.join(src, 'third_party', 'rust', 'chromium_crates_io',
                          'vendor')
    for name, version, sha256 in read_list(list_file):
        dest = os.path.join(vendor, f'{name}-{epoch(version)}')
        if installed_version(dest) == version:
            continue
        data = download(name, version, sha256, cache)
        unpack(data, name, version, dest)
        print(f'{name} {version} -> {os.path.relpath(dest, src)}')


if __name__ == '__main__':
    main()
