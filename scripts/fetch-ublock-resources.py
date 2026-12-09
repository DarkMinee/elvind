#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Downloads uBlock Origin (ublock-origin.txt) and builds the ad blocker
resources from it (ADR 9), into third_party/elvind_adblock_resources:
resources.json and uBlock's LICENSE.txt. The build copies both next to
Elvind (elvind/adblock:resources).

The archive is downloaded once into the cache folder and checked against
the sha256 in the list. Only the files the resources need are unpacked;
nothing from it is run.

Usage: fetch-ublock-resources.py <chromium src> <ublock-origin.txt> <cache folder>
"""

import hashlib
import io
import os
import shutil
import sys
import tarfile
import urllib.request

import importlib.util

_spec = importlib.util.spec_from_file_location(
    'build_adblock_resources',
    os.path.join(os.path.dirname(os.path.abspath(__file__)),
                 'build-adblock-resources.py'))
build_resources = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(build_resources)

URL = 'https://codeload.github.com/gorhill/uBlock/tar.gz/refs/tags/{tag}'
KEEP = ('LICENSE.txt', 'src/js/', 'src/web_accessible_resources/')


def read_list(path):
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if line:
                tag, sha256 = line.split()
                return tag, sha256.lower()
    raise SystemExit(f'No uBlock Origin version in {path}')


def download(tag, sha256, cache):
    path = os.path.join(cache, f'uBlock-{tag}.tar.gz')
    if os.path.exists(path):
        with open(path, 'rb') as f:
            data = f.read()
        if hashlib.sha256(data).hexdigest() == sha256:
            return data
    url = URL.format(tag=tag)
    print(f'Downloading {url}')
    request = urllib.request.Request(url, headers={'User-Agent': 'elvind-build'})
    with urllib.request.urlopen(request, timeout=120) as response:
        data = response.read()
    digest = hashlib.sha256(data).hexdigest()
    if digest != sha256:
        raise SystemExit(f'uBlock {tag}: sha256 {digest} does not match the '
                         f'list ({sha256})')
    os.makedirs(cache, exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)
    return data


def unpack(data, dest):
    shutil.rmtree(dest, ignore_errors=True)
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:gz') as tar:
        for member in tar.getmembers():
            if not member.isfile():
                continue
            rel = member.name.split('/', 1)[1] if '/' in member.name else ''
            parts = rel.split('/')
            if not rel or '..' in parts or ':' in rel:
                continue
            if not any(rel == k or rel.startswith(k) for k in KEEP):
                continue
            target = os.path.join(dest, *parts)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with tar.extractfile(member) as src, open(target, 'wb') as out:
                shutil.copyfileobj(src, out)


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    src, list_file, cache = sys.argv[1:]
    tag, sha256 = read_list(list_file)
    out_dir = os.path.join(src, 'third_party', 'elvind_adblock_resources')
    stamp = os.path.join(out_dir, 'VERSION')
    script = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          'build-adblock-resources.py')
    wanted = f'{tag} {sha256} {os.path.getmtime(script)}'
    if os.path.exists(stamp):
        with open(stamp, encoding='utf-8') as f:
            if f.read().strip() == wanted:
                return
    data = download(tag, sha256, cache)
    work = os.path.join(cache, f'uBlock-{tag}')
    unpack(data, work)
    os.makedirs(out_dir, exist_ok=True)
    build_resources.main_with(work, os.path.join(out_dir, 'resources.json'))
    shutil.copyfile(os.path.join(work, 'LICENSE.txt'),
                    os.path.join(out_dir, 'LICENSE.txt'))
    shutil.rmtree(work, ignore_errors=True)
    with open(stamp, 'w', encoding='utf-8') as f:
        f.write(wanted + '\n')


if __name__ == '__main__':
    main()
